/* SPDX-License-Identifier: MIT
 * Foreground snapshot of the guest IPv4 connection tracker. One GET dump
 * on a fresh socket, no group memberships, event stream or counter resets.
 */
#include <errno.h>
#include <poll.h>
#include <linux/netlink.h>
#include <linux/netfilter/nfnetlink_conntrack.h>
#include <linux/netfilter/nf_conntrack_tcp.h>

struct ct_slice {const unsigned char *p; size_t len;};
struct ct_end {uint32_t addr; uint16_t port;};
struct ct_pair {struct ct_end src,dst; unsigned char proto,type,code;uint16_t id;};
struct ct_flow {struct ct_pair orig,reply; uint32_t status,timeout; unsigned char state;};

static int ct_attrs(struct ct_slice s,struct ct_slice a[],size_t n){
    memset(a,0,n*sizeof *a);
    while(s.len){
        struct nlattr h;
        if(s.len<sizeof h)return 0;
        memcpy(&h,s.p,sizeof h);
        size_t used=NLA_ALIGN(h.nla_len);
        if(h.nla_len<sizeof h||used>s.len)return 0;
        size_t k=h.nla_type&NLA_TYPE_MASK;
        if(k&&k<n){
            if(a[k].p)return 0;
            a[k]=(struct ct_slice){s.p+sizeof h,h.nla_len-sizeof h};
        }
        s.p+=used;s.len-=used;
    }
    return 1;
}
static int ct_copy(struct ct_slice s,void *dst,size_t len){
    if(!s.p||s.len!=len)return 0;
    memcpy(dst,s.p,len);
    return 1;
}
#define CT_FIELD(a,d) ct_copy((a),&(d),sizeof(d))
#define CT_PARSE(s,a) ct_attrs((s),(a),sizeof(a)/sizeof((a)[0]))
static int ct_tuple(struct ct_slice s,struct ct_pair *t){
    struct ct_slice f[CTA_TUPLE_MAX+1],ip[CTA_IP_MAX+1],pr[CTA_PROTO_MAX+1];
    if(!CT_PARSE(s,f)||!CT_PARSE(f[CTA_TUPLE_IP],ip)||!CT_PARSE(f[CTA_TUPLE_PROTO],pr)||
       !CT_FIELD(ip[CTA_IP_V4_SRC],t->src.addr)||!CT_FIELD(ip[CTA_IP_V4_DST],t->dst.addr)||
       !CT_FIELD(pr[CTA_PROTO_NUM],t->proto))return 0;
    if(t->proto==IPPROTO_TCP||t->proto==IPPROTO_UDP){
        if(!CT_FIELD(pr[CTA_PROTO_SRC_PORT],t->src.port)||!CT_FIELD(pr[CTA_PROTO_DST_PORT],t->dst.port))return 0;
        t->src.port=ntohs(t->src.port);t->dst.port=ntohs(t->dst.port);
    }else if(t->proto==IPPROTO_ICMP){
        if(!CT_FIELD(pr[CTA_PROTO_ICMP_TYPE],t->type)||!CT_FIELD(pr[CTA_PROTO_ICMP_CODE],t->code)||
           !CT_FIELD(pr[CTA_PROTO_ICMP_ID],t->id))return 0;
        t->id=ntohs(t->id);
    }
    return 1;
}
static int ct_decode(struct ct_slice payload,struct ct_flow *r){
    struct nfgenmsg hdr;
    struct ct_slice a[CTA_MAX+1];
    if(payload.len<sizeof hdr)return 0;
    memcpy(&hdr,payload.p,sizeof hdr);
    if(hdr.nfgen_family!=AF_INET||hdr.version!=NFNETLINK_V0)return 0;
    payload.p+=sizeof hdr;payload.len-=sizeof hdr;
    memset(r,0,sizeof *r);
    if(!CT_PARSE(payload,a)||!ct_tuple(a[CTA_TUPLE_ORIG],&r->orig)||
       !ct_tuple(a[CTA_TUPLE_REPLY],&r->reply)||r->orig.proto!=r->reply.proto||
       !CT_FIELD(a[CTA_STATUS],r->status)||!CT_FIELD(a[CTA_TIMEOUT],r->timeout))return 0;
    r->status=ntohl(r->status);r->timeout=ntohl(r->timeout);
    if(r->orig.proto==IPPROTO_TCP&&a[CTA_PROTOINFO].p){
        struct ct_slice p[CTA_PROTOINFO_MAX+1],t[CTA_PROTOINFO_TCP_MAX+1];
        if(!CT_PARSE(a[CTA_PROTOINFO],p)||!CT_PARSE(p[CTA_PROTOINFO_TCP],t)||
           !CT_FIELD(t[CTA_PROTOINFO_TCP_STATE],r->state))return 0;
    }
    return 1;
}
#undef CT_PARSE
#undef CT_FIELD
static const char *ct_tcp_state(unsigned state){
    switch(state){
    case TCP_CONNTRACK_SYN_SENT:return "SYN_SENT";
    case TCP_CONNTRACK_SYN_RECV:return "SYN_RECV";
    case TCP_CONNTRACK_ESTABLISHED:return "ESTABLISHED";
    case TCP_CONNTRACK_FIN_WAIT:return "FIN_WAIT";
    case TCP_CONNTRACK_CLOSE_WAIT:return "CLOSE_WAIT";
    case TCP_CONNTRACK_LAST_ACK:return "LAST_ACK";
    case TCP_CONNTRACK_TIME_WAIT:return "TIME_WAIT";
    case TCP_CONNTRACK_CLOSE:return "CLOSE";
    default:return "UNKNOWN";
    }
}
static void ct_endpoint(struct ct_end e,int show_port){
    char addr[INET_ADDRSTRLEN];
    printf("%s",inet_ntop(AF_INET,&e.addr,addr,sizeof addr)?addr:"?");
    if(show_port)printf(":%u",(unsigned)e.port);
}
static int ct_changed(struct ct_end a,struct ct_end b){return a.addr!=b.addr||a.port!=b.port;}
static void ct_print(const struct ct_flow *r){
    unsigned p=r->orig.proto;
    int ports=p==IPPROTO_TCP||p==IPPROTO_UDP;
    if(p==IPPROTO_TCP)printf("tcp ");
    else if(p==IPPROTO_UDP)printf("udp ");
    else if(p==IPPROTO_ICMP)printf("icmp ");
    else printf("ip/%u ",p);
    ct_endpoint(r->orig.src,ports);
    printf(" -> ");ct_endpoint(r->orig.dst,ports);
    if(ct_changed(r->orig.dst,r->reply.src)){printf(" DNAT ");ct_endpoint(r->reply.src,ports);}
    if(ct_changed(r->orig.src,r->reply.dst)){printf(" SNAT ");ct_endpoint(r->reply.dst,ports);}
    if(p==IPPROTO_TCP)printf(" %s",ct_tcp_state(r->state));
    if(p==IPPROTO_ICMP)printf(" type=%u code=%u id=%u",r->orig.type,r->orig.code,r->orig.id);
    printf(" %s %us\n",r->status&IPS_SEEN_REPLY?"REPLIED":"UNREPLIED",(unsigned)r->timeout);
}
enum {CT_LIST=(NFNL_SUBSYS_CTNETLINK<<8)|IPCTNL_MSG_CT_GET,
      CT_ENTRY=(NFNL_SUBSYS_CTNETLINK<<8)|IPCTNL_MSG_CT_NEW};
struct ct_query {struct nlmsghdr h;struct nfgenmsg nf;};
static struct ct_query ct_request(void){
    struct ct_query q={0};
    q.h.nlmsg_len=NLMSG_LENGTH(sizeof q.nf);
    q.h.nlmsg_type=CT_LIST;q.h.nlmsg_flags=NLM_F_REQUEST|NLM_F_DUMP;
    q.h.nlmsg_seq=1;q.nf.nfgen_family=AF_INET;q.nf.version=NFNETLINK_V0;
    return q;
}
/* Returns 1 for a complete dump, 0 to continue and -1 for a failed dump. */
static int ct_batch(const unsigned char *buf,size_t len,unsigned only,unsigned *count){
    while(len){
        struct nlmsghdr h;
        if(len<sizeof h)goto bad;
        memcpy(&h,buf,sizeof h);
        if(h.nlmsg_len<NLMSG_HDRLEN||h.nlmsg_len>len||NLMSG_ALIGN(h.nlmsg_len)>len||
           h.nlmsg_seq!=1||(h.nlmsg_flags&NLM_F_DUMP_INTR))goto bad;
        struct ct_slice data={buf+NLMSG_HDRLEN,h.nlmsg_len-NLMSG_HDRLEN};
        if(h.nlmsg_type==NLMSG_ERROR||h.nlmsg_type==NLMSG_DONE){
            int code=0;
            if(data.len){
                if(data.len<sizeof code)goto bad;
                memcpy(&code,data.p,sizeof code);
            }
            if(code<0&&code>=-4095){errno=-code;return -1;}
            if(code||h.nlmsg_type!=NLMSG_DONE||NLMSG_ALIGN(h.nlmsg_len)!=len)goto bad;
            return 1;
        }
        if(h.nlmsg_type!=CT_ENTRY)goto bad;
        struct ct_flow r;
        if(!ct_decode(data,&r))goto bad;
        if(!only||r.orig.proto==only){ct_print(&r);(*count)++;}
        buf+=NLMSG_ALIGN(h.nlmsg_len);len-=NLMSG_ALIGN(h.nlmsg_len);
    }
    return 0;
bad:
    errno=EPROTO;return -1;
}
static int ct_read(int fd,unsigned only,unsigned *count){
    struct sockaddr_nl kernel={.nl_family=AF_NETLINK};
    struct ct_query q=ct_request();
    if(sendto(fd,&q,q.h.nlmsg_len,0,(void*)&kernel,sizeof kernel)!=(ssize_t)q.h.nlmsg_len)return -1;
    unsigned char buf[65536];
    for(;;){
        struct pollfd wait={.fd=fd,.events=POLLIN};
        int ready=poll(&wait,1,4000);
        if(!ready){errno=ETIMEDOUT;return -1;}
        if(ready<0)return -1;
        struct sockaddr_nl from={0};
        struct iovec vec={buf,sizeof buf};
        struct msghdr m={.msg_name=&from,.msg_namelen=sizeof from,.msg_iov=&vec,.msg_iovlen=1};
        ssize_t got=recvmsg(fd,&m,MSG_DONTWAIT);
        if(got<0)return -1;
        if(!got||(m.msg_flags&MSG_TRUNC)||m.msg_namelen!=sizeof from||
           from.nl_family!=AF_NETLINK||from.nl_pid){errno=EPROTO;return -1;}
        int result=ct_batch(buf,(size_t)got,only,count);
        if(result)return result;
    }
}
static int panel_connections(unsigned only){
    int fd=socket(AF_NETLINK,SOCK_RAW|SOCK_CLOEXEC,NETLINK_NETFILTER);
    unsigned count=0;
    int rc=fd<0?-1:ct_read(fd,only,&count);
    int err=errno;
    if(fd>=0)close(fd);
    if(rc!=1){
        fprintf(stderr,"IPv4 connection list incomplete (%s)\n",strerror(err));
        return 1;
    }
    printf("%u tracked IPv4 %sentries\n",count,only==IPPROTO_TCP?"TCP ":only==IPPROTO_UDP?"UDP ":"");
    return ferror(stdout)?1:0;
}
