/* SPDX-License-Identifier: MIT
 * Read eight known rules straight from the guest kernel. Compiled into the
 * verification state reader only. No libiptc, commands or rule writes.
 * Tables are small and have no user-defined chains. Bound every offset
 * before copying a structure. Ignore padding, bookkeeping and counters
 * when checking rule semantics. Keep counts in rule order.
 */
#ifndef WNDR_FW_READBACK_H
#define WNDR_FW_READBACK_H
#include <arpa/inet.h>
#include <inttypes.h>
#include <linux/netfilter_ipv4/ip_tables.h>
#include <linux/netfilter/nf_conntrack_common.h>
#include <linux/netfilter/xt_state.h>
#include <linux/netfilter/nf_nat.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

enum fw_kind { FW_EST, FW_DHCP, FW_DROP, FW_OUT, FW_IN, FW_NAT, FW_SAME_OUT, FW_SAME_IN,
               FW_ALLOW_POLICY, FW_DROP_POLICY, FW_END };
struct fw_result { uint64_t count[6]; };

static int fw_interface(const char *actual,const unsigned char *mask,const char *name){
    unsigned n=(unsigned)strlen(name);
    if(strncmp(actual,name,IFNAMSIZ))return 0;
    for(unsigned i=0;i<IFNAMSIZ;i++)
        if(mask[i]!=(n && i<=n ? 255 : 0))return 0;
    return 1;
}

static int fw_ip(const struct ipt_ip *ip,enum fw_kind k){
    const char *in=k==FW_OUT||k==FW_SAME_OUT||k==FW_SAME_IN?"br0":k==FW_EST||k==FW_DHCP||k==FW_DROP||k==FW_IN?"eth1":"";
    const char *out=k==FW_IN||k==FW_SAME_OUT||k==FW_SAME_IN?"br0":k==FW_OUT||k==FW_NAT?"eth1":"";
    int src=k==FW_OUT||k==FW_NAT||k==FW_SAME_OUT, dst=k==FW_IN||k==FW_SAME_IN;
    const uint32_t network=htonl(lan_now.ip&lan_now.mask), mask=htonl(lan_now.mask);
    return !ip->flags&&!ip->invflags&&ip->proto==(k==FW_DHCP?17:0)&&
        fw_interface(ip->iniface,ip->iniface_mask,in)&&fw_interface(ip->outiface,ip->outiface_mask,out)&&
        ip->src.s_addr==(src?network:0)&&ip->smsk.s_addr==(src?mask:0)&&
        ip->dst.s_addr==(dst?network:0)&&ip->dmsk.s_addr==(dst?mask:0);
}

static int fw_match(const unsigned char *p,unsigned n,enum fw_kind k){
    if(k!=FW_EST&&k!=FW_DHCP&&k!=FW_OUT&&k!=FW_IN&&k!=FW_SAME_OUT&&k!=FW_SAME_IN)return !n;
    struct xt_entry_match m;
    if(n<sizeof m)return 0;
    memcpy(&m,p,sizeof m);
    if(m.u.user.match_size!=n||m.u.user.revision)return 0;
    if(k==FW_DHCP){
        struct xt_udp u;
        if(n!=XT_ALIGN(sizeof m+sizeof u)||strncmp(m.u.user.name,"udp",sizeof m.u.user.name))return 0;
        memcpy(&u,p+sizeof m,sizeof u);
        return !u.invflags&&u.spts[0]==67&&u.spts[1]==67&&u.dpts[0]==68&&u.dpts[1]==68;
    }
    struct xt_state_info s;
    if(n!=XT_ALIGN(sizeof m+sizeof s)||strncmp(m.u.user.name,"state",sizeof m.u.user.name))return 0;
    memcpy(&s,p+sizeof m,sizeof s);
    unsigned bits=XT_STATE_BIT(IP_CT_ESTABLISHED)|XT_STATE_BIT(IP_CT_RELATED);
    if(k==FW_OUT||k==FW_SAME_OUT)bits|=XT_STATE_BIT(IP_CT_NEW);
    return s.statemask==bits;
}

static int fw_target(const unsigned char *p,unsigned n,enum fw_kind k){
    struct xt_entry_target t;
    if(n<sizeof t)return 0;
    memcpy(&t,p,sizeof t);
    if(t.u.user.target_size!=n||t.u.user.revision)return 0;
    if(k==FW_NAT){
        struct nf_nat_ipv4_multi_range_compat range;
        if(n!=XT_ALIGN(sizeof t+sizeof range)||strncmp(t.u.user.name,"MASQUERADE",sizeof t.u.user.name))return 0;
        memcpy(&range,p+sizeof t,sizeof range);
        const struct nf_nat_ipv4_range *r=range.range;
        return range.rangesize==1&&!r->flags&&!r->min_ip&&!r->max_ip&&!r->min.all&&!r->max.all;
    }
    if(k==FW_END){
        struct xt_error_target end;
        if(n!=XT_ALIGN(sizeof end)||strncmp(t.u.user.name,"ERROR",sizeof t.u.user.name))return 0;
        memcpy(&end,p,sizeof end);
        return !strncmp(end.errorname,"ERROR",sizeof end.errorname);
    }
    struct xt_standard_target s;
    if(n!=XT_ALIGN(sizeof s)||t.u.user.name[0])return 0;
    memcpy(&s,p,sizeof s);
    return s.verdict==-(int)(k==FW_DROP||k==FW_DROP_POLICY?NF_DROP:NF_ACCEPT)-1;
}

static int fw_entry(const unsigned char *p,unsigned size,unsigned *off,
                    enum fw_kind k,struct fw_result *result){
    struct ipt_entry e;
    if(*off>size||size-*off<sizeof e)return 0;
    p+=*off;
    memcpy(&e,p,sizeof e);
    if(e.next_offset>size-*off||e.target_offset<sizeof e||e.target_offset>e.next_offset||
       !fw_ip(&e.ip,k)||!fw_match(p+sizeof e,e.target_offset-sizeof e,k)||
       !fw_target(p+e.target_offset,e.next_offset-e.target_offset,k))return 0;
    if(k<=FW_NAT)result->count[k]=e.counters.pcnt;
    *off+=e.next_offset;
    return 1;
}

static int fw_table(const struct ipt_getinfo *info,const unsigned char *data,
                    int nat,struct fw_result *result){
    /* 14 = INPUT, FORWARD, OUTPUT. 27 = all hooks except FORWARD. */
    if(info->valid_hooks!=(nat?27u:14u)||info->num_entries!=(nat?6u:11u))return 0;
    unsigned off=0;
    for(unsigned h=0;h<NF_INET_NUMHOOKS;h++){
        if(!(info->valid_hooks&(1u<<h)))continue;
        if(off!=info->hook_entry[h])return 0;
        if(!nat&&h==NF_INET_LOCAL_IN){
            for(int k=FW_EST;k<=FW_DROP;k++)if(!fw_entry(data,info->size,&off,k,result))return 0;
        }else if(!nat&&h==NF_INET_FORWARD){
            if(!fw_entry(data,info->size,&off,FW_OUT,result)||!fw_entry(data,info->size,&off,FW_IN,result)||
               !fw_entry(data,info->size,&off,FW_SAME_OUT,result)||!fw_entry(data,info->size,&off,FW_SAME_IN,result))return 0;
        }else if(nat&&h==NF_INET_POST_ROUTING){
            if(!fw_entry(data,info->size,&off,FW_NAT,result))return 0;
        }
        if(off!=info->underflow[h]||
           !fw_entry(data,info->size,&off,h==NF_INET_FORWARD?FW_DROP_POLICY:FW_ALLOW_POLICY,result))return 0;
    }
    return fw_entry(data,info->size,&off,FW_END,result)&&off==info->size;
}

static const char *fw_fetch(int fd,int nat,struct fw_result *result){
    struct ipt_getinfo info={0};
    const char *name=nat?"nat":"filter";
    strcpy(info.name,name);
    socklen_t len=sizeof info;
    if(getsockopt(fd,IPPROTO_IP,IPT_SO_GET_INFO,&info,&len)||len!=sizeof info||
       !info.size||info.size>16384||strncmp(info.name,name,sizeof info.name))return "table-info";
    size_t bytes=sizeof(struct ipt_get_entries)+info.size;
    struct ipt_get_entries *got=calloc(1,bytes);
    if(!got)return "memory";
    len=(socklen_t)bytes;
    strcpy(got->name,name);
    got->size=info.size;
    const char *err=NULL;
    if(getsockopt(fd,IPPROTO_IP,IPT_SO_GET_ENTRIES,got,&len)||len!=bytes||
       got->size!=info.size||strncmp(got->name,name,sizeof got->name))err="table-read";
    else if(!fw_table(&info,(const unsigned char *)got->entrytable,nat,result))err="rule-mismatch";
    free(got);
    return err;
}

static int fw_read(FILE *out){
    struct fw_result result={{0}};
    int fd=socket(AF_INET,SOCK_RAW,IPPROTO_RAW);
    const char *table="filter";
    const char *err=fd<0?"socket":fw_fetch(fd,0,&result);
    if(!err){table="nat";err=fw_fetch(fd,1,&result);}
    if(fd>=0)close(fd);
    if(err)fprintf(out,"Firewall readback failed at %s (%s)\n",table,err);
    return !err&&!ferror(out);
}
#endif
