/* Independent read-only software router state backend. SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "lan-plan.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <net/if.h>
#include <linux/if_bridge.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef STATE_ROOT
#define STATE_ROOT ""
#endif
#define RECORD (sizeof(struct lease_t))
#define MAX_LEASE 1024
#define MAX_FDB 2048
#define MAX_ARP 2048
#define MAX_CLIENT (MAX_LEASE+MAX_FDB+MAX_ARP)
#define MAX_TEXT 131072
#define MACLEN 6

struct lease { unsigned char mac[6], ip[4], name[64]; uint32_t time; };
struct learned { unsigned char mac[6]; unsigned port; uint32_t age; };
struct arp { unsigned char mac[6], ip[4]; };
static struct lease leases[MAX_LEASE]; static size_t nl, blank_leases;
static struct learned fdb[MAX_FDB]; static size_t nf;
static struct arp arp[MAX_ARP]; static size_t na;
static int le, fe, ae;
static int64_t lease_mtime;
static char remaining[8]="";
static const char *names[]={"eth1","eth0","eth2","eth3","eth4","br0"};
static const char *labels[]={"WAN","LAN1","LAN2","LAN3","LAN4","LAN"};
static unsigned char buf[MAX_TEXT+1];
static int readpath(const char *path,unsigned char *out,size_t cap,size_t *len,struct stat *meta) {
    char p[1024]; struct stat before, after;
    int x=snprintf(p,sizeof p,"%s%s",STATE_ROOT,path);
    if(x<0||(size_t)x>=sizeof p)return ENAMETOOLONG;
    int fd=open(p,O_RDONLY|O_CLOEXEC|O_NONBLOCK|O_NOFOLLOW);
    if(fd<0)return errno;
    if(fstat(fd,&before)<0){int e=errno;close(fd);return e;}
    if(!S_ISREG(before.st_mode)){close(fd);return EINVAL;}
    size_t off=0;
    while(off<cap){
        ssize_t n=read(fd,out+off,cap-off);
        if(n<0){if(errno==EINTR)continue;int e=errno;close(fd);return e;}
        if(!n)break;
        off+=(size_t)n;
    }
    /* Kernel views supply their data through read(). Keep the initial type
       check everywhere and both checks for leases and ordinary files. */
    int view=!meta&&(!strncmp(path,"/sys/",5)||!strncmp(path,"/proc/",6));
    if(!view&&fstat(fd,&after)<0){int e=errno;close(fd);return e;}
    close(fd);
    if(off==cap)return EOVERFLOW; /* never present a capped snapshot as complete */
    if(meta){
        if(before.st_size!=after.st_size||before.st_ino!=after.st_ino||
            before.st_mtim.tv_sec!=after.st_mtim.tv_sec||before.st_mtim.tv_nsec!=after.st_mtim.tv_nsec||
            before.st_ctim.tv_sec!=after.st_ctim.tv_sec||before.st_ctim.tv_nsec!=after.st_ctim.tv_nsec||
            after.st_size<0||(uintmax_t)after.st_size!=off)return EAGAIN;
        *meta=after;
    }
    *len=off;return 0;
}
static int readtext(const char *path,char *out,size_t size){
    size_t n; int e=readpath(path,(unsigned char*)out,size-1,&n,NULL);
    if(e)return e;
    if(memchr(out,0,n))return EINVAL;
    out[n]=0;return 0;
}
static void quotedn(const unsigned char *p,size_t n){
    putchar('"');
    for(size_t i=0;i<n&&p[i];++i){
        unsigned c=p[i];
        if(c=='"'||c=='\\')printf("\\%c",c);
        else if(c<32||c>=127||c=='<'||c=='>'||c=='&')printf("\\u%04x",c);
        else putchar((int)c);
    }
    putchar('"');
}
static void q(const char *s){if(!s)fputs("null",stdout);else quotedn((const unsigned char*)s,strlen(s));}
static void mac(const unsigned char *m){printf("\"%02x:%02x:%02x:%02x:%02x:%02x\"",m[0],m[1],m[2],m[3],m[4],m[5]);}
static void ip(const unsigned char *a){printf("\"%u.%u.%u.%u\"",a[0],a[1],a[2],a[3]);}
static void errval(int e){if(e)q(strerror(e));else fputs("null",stdout);}
static int mac_valid(const unsigned char *m){static const unsigned char zero[6];return !(m[0]&1)&&memcmp(m,zero,6)!=0;}
static int ip_valid(const unsigned char *a){return a[0]!=0&&a[0]<224&&a[0]!=127;}
static int parse_mac(const char *s,unsigned char *m){
    unsigned x[6];int n=0;
    if(strlen(s)!=17||sscanf(s,"%2x:%2x:%2x:%2x:%2x:%2x%n",x,x+1,x+2,x+3,x+4,x+5,&n)!=6||n!=17)return 0;
    for(int i=0;i<17;i++)if(i%3==2?s[i]!=':':!isxdigit((unsigned char)s[i]))return 0;
    for(int i=0;i<6;i++)m[i]=(unsigned char)x[i];
    return 1;
}
#include "components/broadcom/status.h"
/* Keep the first appearance of each client and every observation in input
 * order. A nonzero link is one plus the array offset, local to that source. */
enum source { LEASE_ROW, BRIDGE_ROW, ARP_ROW };
struct chain { uint16_t first, last; };
struct client {
    unsigned char mac[6];
    uint16_t collision;
    struct chain rows[3];
};
#define BUCKETS 1024
struct client_index {
    uint16_t bucket[BUCKETS];
    struct client clients[MAX_CLIENT];
    uint16_t lease_next[MAX_LEASE], bridge_next[MAX_FDB], arp_next[MAX_ARP];
};
_Static_assert(MAX_CLIENT <= UINT16_MAX, "client link range");
_Static_assert(sizeof(struct client_index) <= MAX_LEASE*RECORD+1+MAX_CLIENT*MACLEN,
               "stay within the original scratch space");
/* The lease comparison finishes before indexing starts. No index survives
 * the request, and the two reads used to check lease stability stay separate. */
static union {
    unsigned char copy[MAX_LEASE*RECORD+1];
    struct client_index index;
} scratch;

static void append_row(struct client_index *idx,size_t *count,const unsigned char *mac,
                       enum source src,uint16_t *next,size_t row){
    unsigned key=0;
    for(size_t k=0;k<MACLEN;k++)key=key*33u+mac[k];
    uint16_t *head=&idx->bucket[key%BUCKETS],id=*head;
    while(id && memcmp(idx->clients[id-1].mac,mac,MACLEN))
        id=idx->clients[id-1].collision;
    if(!id){
        /* Each input row adds at most one client. The readers enforce the
         * three limits whose sum is MAX_CLIENT. */
        struct client *fresh=&idx->clients[*count];
        memset(fresh,0,sizeof *fresh);
        memcpy(fresh->mac,mac,MACLEN);
        fresh->collision=*head;
        (*count)++;
        id=(uint16_t)*count;
        *head=id;
    }
    struct chain *list=&idx->clients[id-1].rows[src];
    next[row]=0;
    if(list->last)next[list->last-1]=(uint16_t)(row+1);
    else list->first=(uint16_t)(row+1);
    list->last=(uint16_t)(row+1);
}

static size_t index_clients(struct client_index *idx){
    size_t count=0;
    memset(idx->bucket,0,sizeof idx->bucket);
    for(size_t i=0;i<nl;i++)append_row(idx,&count,leases[i].mac,LEASE_ROW,idx->lease_next,i);
    for(size_t i=0;i<nf;i++)append_row(idx,&count,fdb[i].mac,BRIDGE_ROW,idx->bridge_next,i);
    for(size_t i=0;i<na;i++)append_row(idx,&count,arp[i].mac,ARP_ROW,idx->arp_next,i);
    return count;
}

static int readleases(void){
    unsigned char *copybuf=scratch.copy;
    struct stat s,t;size_t n=0,m=0;int e=EAGAIN;
    /* Historical writer truncates then rewrites. Two matching reads and metadata
       checks reduce torn snapshots; not a lock or cross-source atomic guarantee. */
    for(unsigned attempt=0;attempt<3;attempt++){
        e=readpath("/tmp/udhcpd.leases",buf,MAX_LEASE*RECORD+1,&n,&s);
        if(e)continue;
        e=readpath("/tmp/udhcpd.leases",copybuf,sizeof scratch.copy,&m,&t);
        if(e)continue;
        if(n!=m||n%RECORD||s.st_ino!=t.st_ino||s.st_mtim.tv_sec!=t.st_mtim.tv_sec||s.st_mtim.tv_nsec!=t.st_mtim.tv_nsec||memcmp(buf,copybuf,n)){e=EAGAIN;continue;}
        lease_mtime=(int64_t)t.st_mtime; e=0; break;
    }
    if(e)return e;
    for(size_t off=0;off<n;off+=RECORD){
        struct lease_t lease;
        memcpy(&lease,buf+off,sizeof lease);
        if(!mac_valid(lease.chaddr)||!ip_valid((const unsigned char *)&lease.yiaddr)){blank_leases++;continue;}
        struct lease *l=&leases[nl++];
        memcpy(l->mac,lease.chaddr,6);memcpy(l->ip,&lease.yiaddr,4);
        l->time=ntohl(lease.expires);memcpy(l->name,lease.hostname,sizeof l->name);
    }
    return 0;
}
static int readfdb(void){
    size_t n=0;
    /* FDB sysfs accepts only whole records: cap is an exact record multiple. */
    int e=readpath("/sys/class/net/br0/brforward",buf,MAX_FDB*sizeof(struct __fdb_entry),&n,NULL);
    if(e)return e;
    if(n%sizeof(struct __fdb_entry))return EINVAL;
    for(size_t i=0;i<n;i+=sizeof(struct __fdb_entry)){
        struct __fdb_entry r;memcpy(&r,buf+i,sizeof r);
        if(r.is_local||!mac_valid(r.mac_addr))continue;
        struct learned *f=&fdb[nf++];memcpy(f->mac,r.mac_addr,6);
        f->port=(unsigned)r.port_no|((unsigned)r.port_hi<<8);f->age=r.ageing_timer_value;
    }
    return 0;
}
static int readarp(void){
    int e=readtext("/proc/net/arp",(char*)buf,sizeof buf);if(e)return e;
    char *save=NULL;
    for(char *l=strtok_r((char*)buf,"\n",&save);l;l=strtok_r(NULL,"\n",&save)){
        char a[64],m[32],mask[32],iface[IFNAMSIZ];unsigned hw,flags;
        if(sscanf(l,"%63s %x %x %31s %31s %15s",a,&hw,&flags,m,mask,iface)!=6)continue;
        if(hw!=1||!(flags&2)||strcmp(iface,"br0"))continue;
        struct arp r;
        if(inet_pton(AF_INET,a,r.ip)!=1||!ip_valid(r.ip)||!parse_mac(m,r.mac)||!mac_valid(r.mac))continue;
        if(na==MAX_ARP){na=0;return EOVERFLOW;}
        arp[na++]=r;
    }
    return 0;
}
struct netcount {uint64_t c[16];int ok;};
static struct netcount counters[6];static int ce;
static void readcounters(void){
    ce=readtext("/proc/net/dev",(char*)buf,sizeof buf);if(ce)return;
    char *save=NULL;
    for(char *line=strtok_r((char*)buf,"\n",&save);line;line=strtok_r(NULL,"\n",&save)){
        char *c=strchr(line,':');if(!c)continue;*c=0;
        while(isspace((unsigned char)*line))line++;
        char *end=c;while(end>line&&isspace((unsigned char)end[-1]))*--end=0;
        for(size_t i=0;i<6;i++)if(!strcmp(line,names[i])){
            uint64_t *a=counters[i].c; char *p=c+1;int ok=1;
            for(size_t j=0;j<16;j++){
                while(isspace((unsigned char)*p))p++;
                if(!isdigit((unsigned char)*p)){ok=0;break;}
                errno=0;char *n;uintmax_t v=strtoumax(p,&n,10);
                if(errno||n==p||v>UINT64_MAX||(*n&&!isspace((unsigned char)*n))){ok=0;break;}
                a[j]=(uint64_t)v;p=n;
            }
            counters[i].ok=ok;
        }
    }
}
static int attr(const char *iface,const char *a,char *out,size_t n){
    char p[256];snprintf(p,sizeof p,"/sys/class/net/%s/%s",iface,a);int e=readtext(p,out,n);if(e)return e;
    size_t l=strlen(out);while(l&&isspace((unsigned char)out[l-1]))out[--l]=0;
    return 0;
}
static int64_t num(const char *s,int base){
    char *e;errno=0;if(!s[0]||isspace((unsigned char)s[0]))return -1;
    long long n=strtoll(s,&e,base);if(errno||*e||n<0)return -1;return n;
}
static void attrnum(const char *iface,const char *a,int base){char b[128];int e=attr(iface,a,b,sizeof b);int64_t v=e?-1:num(b,base);if(v<0)fputs("null",stdout);else printf("%" PRId64,v);}
static void attrtxt(const char *iface,const char *a){char b[128];q(attr(iface,a,b,sizeof b)?NULL:b);}
struct address_pair { char ip[INET_ADDRSTRLEN], mask[INET_ADDRSTRLEN]; };
static int getip(int fd,const char *iface,unsigned long req,char out[INET_ADDRSTRLEN]){
    struct ifreq r={0};
    snprintf(r.ifr_name,sizeof r.ifr_name,"%s",iface);
    if(ioctl(fd,req,&r)==0){
        struct sockaddr_in a;
        memcpy(&a,&r.ifr_addr,sizeof a);
        if(inet_ntop(AF_INET,&a.sin_addr,out,INET_ADDRSTRLEN))return 1;
    }
    out[0]=0;
    return 0;
}
/* Read all addresses with the same unbound socket as br0. Close it before
 * opening uptime, counters or sysfs so the file descriptor peak stays put. */
static int sample_addresses(struct address_pair ports[5]){
    char address[16],mask[16];
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    if(fd<0)return 0;
    if(!getip(fd,"br0",SIOCGIFADDR,address)||
       !getip(fd,"br0",SIOCGIFNETMASK,mask)||
       !lan_parse(&lan_now,address,mask)){
        close(fd);
        return 0;
    }
    for(size_t i=0;i<5;i++){
#ifndef STATE_TEST
        getip(fd,names[i],SIOCGIFADDR,ports[i].ip);
        getip(fd,names[i],SIOCGIFNETMASK,ports[i].mask);
#else
        ports[i]=(struct address_pair){0};
#endif
    }
    close(fd);
    return 1;
}
static void interface_json(const struct address_pair ports[5]){
    readcounters();
    printf("\"counter_source_error\":");errval(ce);printf(",\"interfaces\":[");
    const char *fields[]={"rx_bytes","rx_packets","rx_errors","rx_dropped","rx_fifo","rx_frame","rx_compressed","rx_multicast","tx_bytes","tx_packets","tx_errors","tx_dropped","tx_fifo","tx_collisions","tx_carrier","tx_compressed"};
    for(size_t i=0;i<6;i++){
        if(i)putchar(',');
        printf("{\"name\":");q(names[i]);printf(",\"label\":");q(labels[i]);
        const char *ip4=i<5?ports[i].ip:lan_now.address;
        const char *mask=i<5?ports[i].mask:lan_now.netmask;
        printf(",\"ipv4\":");q(*ip4?ip4:NULL);printf(",\"netmask\":");q(*mask?mask:NULL);
        printf(",\"mac\":");attrtxt(names[i],"address");printf(",\"operstate\":");attrtxt(names[i],"operstate");
        printf(",\"carrier\":");attrnum(names[i],"carrier",10);
        if(i<5){printf(",\"speed_mbps\":");attrnum(names[i],"speed",10);printf(",\"duplex\":");attrtxt(names[i],"duplex");}
        if(i>0&&i<5){printf(",\"bridge_port\":");attrnum(names[i],"brport/port_no",0);}
        printf(",\"counters\":");
        if(!counters[i].ok)q(NULL);
        else {
            putchar('{');for(size_t j=0;j<16;j++){
                if(j)putchar(',');
                /* Decimal strings preserve all uint64 bits in JavaScript clients. */
                printf("\"%s\":\"%" PRIu64 "\"",fields[j],counters[i].c[j]);
            }putchar('}');
        }
        putchar('}');
    }
    putchar(']');
}
static void config_json(void){
    int e=readtext("/tmp/rehost-udhcpd.conf",(char*)buf,sizeof buf);
    char start[16]="",end[16]="",mask[16]="",gateway[16]="",dns[16]="",iface[IFNAMSIZ]="";
    int64_t duration=-1,max=-1,flush=-1;
    if(!e){
        char *save=NULL;
        for(char *l=strtok_r((char*)buf,"\n",&save);l;l=strtok_r(NULL,"\n",&save)){
            char a[32],b[32],c[32];int count=sscanf(l,"%31s %31s %31s",a,b,c);unsigned char raw[4];
            if(count<2)continue;
            if(!strcmp(a,"interface")&&strlen(b)<sizeof iface)strcpy(iface,b);
            if(!strcmp(a,"remaining")&&(!strcmp(b,"yes")||!strcmp(b,"no")))strcpy(remaining,b);
            if(!strcmp(a,"max_leases"))max=num(b,10);
            if(!strcmp(a,"auto_time"))flush=num(b,10);
            if(!strcmp(a,"option")&&count==3&&!strcmp(b,"lease"))duration=num(c,10);
            if(!strcmp(a,"start")&&inet_pton(AF_INET,b,raw)==1)strcpy(start,b);
            if(!strcmp(a,"end")&&inet_pton(AF_INET,b,raw)==1)strcpy(end,b);
            if(count==3&&!strcmp(a,"option")&&inet_pton(AF_INET,c,raw)==1){
                if(!strcmp(b,"subnet"))strcpy(mask,c);
                if(!strcmp(b,"router"))strcpy(gateway,c);
                if(!strcmp(b,"dns"))strcpy(dns,c);
            }
        }
    }
    printf("\"dhcp_config\":{\"error\":");errval(e);
    const char *k[]={"start","end","subnet","router","dns","interface","remaining_mode"};
    const char *v[]={start,end,mask,gateway,dns,iface,remaining};
    for(size_t i=0;i<7;i++){printf(",\"%s\":",k[i]);q(*v[i]?v[i]:NULL);}
    const char *nk[]={"configured_lease_s","max_leases","flush_interval_s"};
    int64_t nv[]={duration,max,flush};
    for(size_t i=0;i<3;i++){printf(",\"%s\":",nk[i]);if(nv[i]<0)q(NULL);else printf("%" PRId64,nv[i]);}
    putchar('}');
}
static void clients_json(void){
    le=readleases();fe=readfdb();ae=readarp();
    struct client_index *idx=&scratch.index;
    size_t nc=index_clients(idx);
    const int64_t snapshot=time(NULL);
    printf("\"client_sources\":{\"leases_error\":");errval(le);printf(",\"fdb_error\":");errval(fe);printf(",\"arp_error\":");errval(ae);
    printf(",\"lease_file_mtime_epoch\":");if(le)q(NULL);else printf("%" PRId64,lease_mtime);
    printf(",\"non_client_lease_records\":%zu},\"clients\":[",blank_leases);
    for(size_t i=0;i<nc;i++){
        if(i)putchar(',');
        const struct client *client=&idx->clients[i];
        const unsigned char *m=client->mac;
        int seenf=client->rows[BRIDGE_ROW].first!=0,seena=client->rows[ARP_ROW].first!=0;
        printf("{\"mac\":");mac(m);
        printf(",\"evidence\":");q(seenf?(seena?"fdb_and_arp":"fdb_only"):(seena?"arp_only":"lease_only"));
        printf(",\"leases\":[");int comma=0;
        for(uint16_t link=client->rows[LEASE_ROW].first;link;link=idx->lease_next[link-1]){
            size_t j=link-1;
            if(comma++)putchar(',');
            struct lease *l=&leases[j];printf("{\"ipv4\":");ip(l->ip);printf(",\"hostname\":");quotedn(l->name,64);
            printf(",\"lease_label\":");q(bcm_lan_lease(l->time,remaining,lease_mtime,snapshot));
            printf(",\"time_raw\":%" PRIu32 ",\"time_kind\":",l->time);q(!strcmp(remaining,"yes")?"remaining_at_file_write":(!strcmp(remaining,"no")?"absolute_epoch":"unknown"));
            putchar('}');
        }
        printf("],\"bridge_observations\":[");comma=0;
        for(uint16_t link=client->rows[BRIDGE_ROW].first;link;link=idx->bridge_next[link-1]){
            size_t j=link-1;
            if(comma++)putchar(',');
            printf("{\"port\":%u,\"age_ticks\":%" PRIu32 "}",fdb[j].port,fdb[j].age);
        }
        printf("],\"arp_ipv4\":[");comma=0;
        for(uint16_t link=client->rows[ARP_ROW].first;link;link=idx->arp_next[link-1]){
            size_t j=link-1;
            if(comma++)putchar(',');
            ip(arp[j].ip);
        }
        printf("]}");
    }
    putchar(']');
}
static int64_t file_number(const char *path){
    char s[128];if(readtext(path,s,sizeof s))return -1;
    size_t n=strlen(s);while(n&&isspace((unsigned char)s[n-1]))s[--n]=0;
    return num(s,10);
}
static void json_num(int64_t v){if(v<0)q(NULL);else printf("%" PRId64,v);}
static void wan_json(void){
    int e=readtext("/proc/net/route",(char*)buf,sizeof buf);
    unsigned best_metric=0;uint32_t best_gateway=0;int found=0;
    if(!e){
        char *save=NULL;
        for(char *l=strtok_r((char*)buf,"\n",&save);l;l=strtok_r(NULL,"\n",&save)){
            char iface[IFNAMSIZ];unsigned dst,gw,flags,metric,mask;
            if(sscanf(l,"%15s %x %x %x %*u %*u %u %x",iface,&dst,&gw,&flags,&metric,&mask)!=6)continue;
            if(!strcmp(iface,"eth1")&&!dst&&!mask&&(flags&3)==3&&(!found||metric<best_metric)){
                found=1;best_metric=metric;best_gateway=(uint32_t)gw;
            }
        }
    }
    printf("\"wan\":{\"route_error\":");errval(e);printf(",\"main_table_gateway\":");
    if(found){unsigned char a[4];for(unsigned j=0;j<4;j++)a[j]=(unsigned char)(best_gateway>>(8*j));ip(a);}else q(NULL);
    e=readtext("/tmp/resolv.conf",(char*)buf,sizeof buf);
    printf(",\"dns_error\":");errval(e);printf(",\"dns\":[");int comma=0;
    if(!e){char *save=NULL;
        for(char *l=strtok_r((char*)buf,"\n",&save);l;l=strtok_r(NULL,"\n",&save)){
            char word[32],addr[64];unsigned char a[16];
            if(sscanf(l,"%31s %63s",word,addr)!=2||strcmp(word,"nameserver"))continue;
            if(inet_pton(AF_INET,addr,a)!=1&&inet_pton(AF_INET6,addr,a)!=1)continue;
            if(comma++)putchar(',');
            q(addr);
        }
    }
    int64_t start=file_number("/tmp/wan_time"),expiry=file_number("/tmp/udhcpc0.expires");
    /* wan_time is connection start, NOT DHCP lease start after renewal.
       Exact current duration is available from the scoped DHCP CGI. */
    printf("],\"wan_connection_start_uptime_s\":");json_num(start);
    printf(",\"lease_start_uptime_s\":null");
    printf(",\"lease_expiry_uptime_s\":");json_num(expiry);
    printf(",\"lease_duration_s\":null");
    printf(",\"ipv4_forwarding\":");json_num(file_number("/proc/sys/net/ipv4/ip_forward"));
    putchar('}');
}
#include "nv-store.h"
#include "reservation-record.h"
static void reservations_json(void){
    int e=readtext("/tmp/udhcpd_resrv.conf",(char*)buf,sizeof buf);
    unsigned char ips[64][4],macs[64][6];size_t ni=0,nm=0;
    if(!e&&buf[0]){
        char *line=strchr((char*)buf,'\n');
        if(!line)e=EINVAL;
        else{
            *line++=0;
            char *tail=strchr(line,'\n');if(tail){*tail++=0;while(isspace((unsigned char)*tail))tail++;if(*tail)e=EINVAL;}
            char *save=NULL;
            for(char *t=strtok_r((char*)buf," \t\r",&save);t;t=strtok_r(NULL," \t\r",&save)){
                if(ni==64||inet_pton(AF_INET,t,ips[ni])!=1||!ip_valid(ips[ni])){e=EINVAL;break;}ni++;
            }
            save=NULL;
            for(char *t=strtok_r(line," \t\r",&save);t;t=strtok_r(NULL," \t\r",&save)){
                if(nm==64||!parse_mac(t,macs[nm])||!mac_valid(macs[nm])){e=EINVAL;break;}nm++;
            }
            if(ni!=nm)e=EINVAL;
        }
    }
    struct reservations saved={0};
    struct rs_lists lists;
    int seen=rs_fetch(&lists),valid=0;
    if(seen>0)valid=rs_decode(&saved,&lists);
    else if(!seen){
        size_t len=0;
        unsigned char records[sizeof saved.row+1];
        int err=readpath("/persist/.wndr-lan-reservations-v1",records,sizeof records,&len,NULL);
        valid=err?err==ENOENT:rs_legacy(&saved,records,len);
    }
    if(e==ENOENT&&valid&&!saved.n)e=0;
    printf("\"reservation_source_error\":");errval(e);printf(",\"reservations\":[");
    int same=!e&&valid&&saved.n==ni;
    for(size_t i=0;same&&i<ni;i++)
        same=lan_local(ips[i])&&!memcmp(ips[i],saved.row[i],4)&&!memcmp(macs[i],saved.row[i]+4,6);
    if(!e)for(size_t i=0;i<ni;i++){
        if(i)putchar(',');
        printf("{\"ipv4\":");ip(ips[i]);printf(",\"mac\":");mac(macs[i]);
        if(same)printf(",\"name\":\"%.20s\"",(char*)saved.row[i]+10);
        putchar('}');
    }
    printf("],\"reservations_editable\":%s",same?"true":"false");
}
static void uptime_json(void){
    struct bcm_text up={{0}},version={{0}};
    int ok=ej_sysuptime(0,&up,0,NULL)>=0 && boot_ok;
    printf("\"uptime_seconds\":");
    if(ok)printf("%u.%02u",boot_s,boot_cs);else q(NULL);
    printf(",\"uptime_clock\":");q(ok?reltime_short(boot_s):NULL);
    printf(",\"uptime_label\":");q(ok?up.value:NULL);
    printf(",\"kernel_series\":");
    q(ej_kernel_version(0,&version,0,NULL)==0 && version.value[0]?version.value:NULL);
}
#include "service-processes.h"
#include "tor-listeners.h"
#include "tor-status.h"
static int proc_scan(FILE *out){
    unsigned found;
    int incomplete=!service_processes(&found);
    unsigned mask;int listeners=tor_listeners(&mask);
    struct tor_sample s;
    const char *error=incomplete?"Process scan incomplete":!listeners?"Listener scan incomplete":NULL;
    const char *state=tor_status(error,found,mask,&s);
    fprintf(out,"{\"schema\":1,\"tor\":%s,\"privoxy\":%s,"
        "\"tor_state\":\"%s\",\"bootstrap\":",found&PROC_TOR?"true":"false",
        found&PROC_PROXY?"true":"false",state);
    if(s.progress<0)fputs("null",out);else fprintf(out,"%d",s.progress);
    fputs(",\"tor_error\":",out);q(s.error);
    fputs(",\"tor_tag\":",out);q(*s.tag?s.tag:NULL);
    fputs(",\"tor_summary\":",out);q(*s.summary?s.summary:NULL);
    fputs(",\"tor_reason\":",out);q(*s.reason?s.reason:NULL);
    fputs(",\"tor_count\":",out);if(*s.count)fprintf(out,"%lu",strtoul(s.count,NULL,10));else fputs("null",out);
    fputs(",\"tor_circuit\":",out);if(s.circuit<0)fputs("null",out);else fprintf(out,"%d",s.circuit);
    fprintf(out,",\"tor_pid\":%u",tor_leader);
    fprintf(out,",\"lan_dhcp\":%s,\"wan_dhcp\":%s,\"scan_incomplete\":%s,"
        "\"listener_ok\":%s,\"listener_mask\":%u,\"tcp4_mask\":%u,\"tcp6_mask\":%u}\n",
        found&PROC_LAN?"true":"false",found&PROC_WAN?"true":"false",incomplete?"true":"false",
        listeners?"true":"false",mask,tcp4_mask,tcp6_mask);
    return ferror(out)?1:0;
}
#ifdef WNDR_FIREWALL_AUDIT
#include "components/firewall/readback.h"
#endif
int main(int argc,char **argv){
    const char *mode=argc==2?argv[1]:"all";
    int with_ports=argc<=2&&(!strcmp(mode,"ports")||!strcmp(mode,"all"));
    struct address_pair ports[5];
    if(with_ports){
        if(!sample_addresses(ports))return 1;
    }else if(!lan_live())return 1;
#ifdef WNDR_FIREWALL_AUDIT
    if(argc==2&&!strcmp(argv[1],"audit-firewall"))return fw_read(stdout)?0:1;
#endif
    if(argc==2&&!strcmp(mode,"services"))return proc_scan(stdout);
    if(argc>2||(strcmp(mode,"all")&&strcmp(mode,"ports")&&strcmp(mode,"clients"))){fputs("usage: router-state [all|ports|clients|services]\n",stderr);return 2;}
    printf("{\"schema\":1,");uptime_json();
    if(with_ports){putchar(',');interface_json(ports);putchar(',');wan_json();}
    if(strcmp(mode,"ports")){putchar(',');config_json();putchar(',');clients_json();putchar(',');reservations_json();}
    puts("}");return ferror(stdout)?1:0;
}
