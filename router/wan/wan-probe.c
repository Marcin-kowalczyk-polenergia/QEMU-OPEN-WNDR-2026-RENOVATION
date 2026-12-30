/* SPDX-License-Identifier: MIT
 * Independent, fixed-target IPv4 ICMP monitor. Linux guest only.
 * No DNS, vendor services, Tor, firewall changes, or web-supplied arguments.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define WAN "eth1"
#ifndef DIR
#define DIR "/tmp/wndr-wan-monitor"
#endif
#define CACHE "result"
#ifndef CACHE_OWNER
#define CACHE_OWNER 0
#endif
#ifndef EVENT_DIR
#define EVENT_DIR "/tmp"
#endif
#define BOUND_FILE "wan_time"
#define INTERVAL 30
#define MAX_AGE 75
#define TIMEOUT_MS 1500
#define PACKET 24
enum { UNKNOWN, DOWN, REACHABLE, UNVERIFIED };
enum { NONE, NO_INTERFACE, ADMIN_DOWN, NO_CARRIER, NO_IPV4, NO_ROUTE };
struct config { struct in_addr ip, gateway, mask; unsigned long long epoch, inode; unsigned index; int carrier, reason; long long carrier_changes; };
struct sample { long long when; struct config cfg; int state,target; };

static long long now_ms(void) {
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)) return -1;
    return (long long)t.tv_sec*1000+t.tv_nsec/1000000;
}
static int same(const struct config *a,const struct config *b) {
    return a->index==b->index && a->ip.s_addr==b->ip.s_addr && a->gateway.s_addr==b->gateway.s_addr &&
           a->mask.s_addr==b->mask.s_addr && a->epoch==b->epoch && a->inode==b->inode &&
           a->carrier==b->carrier && a->carrier_changes==b->carrier_changes;
}
/* /proc/net/route IPv4 hex is presented in host byte order on this Linux guest.
 * Select the lowest-metric usable WAN default route, not a LAN default. */
static int routes(FILE *f,struct in_addr *gateway) {
    char line[512], iface[IFNAMSIZ];
    unsigned long dst,gw,flags,metric,mask,best=~0UL;
    int found=0;
    if(!fgets(line,sizeof line,f)) return -1;
    while(fgets(line,sizeof line,f)) {
        if(sscanf(line,"%15s %lx %lx %lx %*s %*s %lu %lx",iface,&dst,&gw,&flags,&metric,&mask)!=6) continue;
        if(!strcmp(iface,WAN)&&!dst&&!mask&&gw&&(flags&3)==3&&!(flags&0x200)&&metric<best&&gw<=UINT32_MAX) {
            gateway->s_addr=(uint32_t)gw; best=metric; found=1;
        }
    }
    return ferror(f)?-1:found;
}
/* Strict sysfs decimal read. Unsupported/unreadable is -1, never zero. */
static long long link_number(FILE *f,long long max) {
    char b[64],*end; long long n;
    if(!fgets(b,sizeof b,f)||ferror(f)||b[0]<'0'||b[0]>'9')return -1;
    errno=0;n=strtoll(b,&end,10);
    if(errno||n<0||n>max||(*end!='\n'&&*end!='\0')||(*end=='\n'&&end[1]))return -1;
    return n;
}
static long long link_attr(const char *path,long long max) {
    FILE *f=fopen(path,"r");long long n;
    if(!f)return -1;
    n=link_number(f,max);fclose(f);return n;
}
/* 1 configured, 0 known down, -1 source error. */
static int config(struct config *c) {
    struct ifreq r; int fd,rc; FILE *f;
    memset(c,0,sizeof *c); memset(&r,0,sizeof r);
    c->carrier=-1;c->carrier_changes=-1;
    snprintf(r.ifr_name,sizeof r.ifr_name,"%s",WAN);
    fd=socket(AF_INET,SOCK_DGRAM,0); if(fd<0) return -1;
    if(ioctl(fd,SIOCGIFINDEX,&r)<0) { rc=errno==ENODEV?0:-1; if(!rc)c->reason=NO_INTERFACE; close(fd); return rc; }
    c->index=(unsigned)r.ifr_ifindex;
    if(ioctl(fd,SIOCGIFFLAGS,&r)<0) { close(fd); return -1; }
    if(!(r.ifr_flags&IFF_UP)) { c->reason=ADMIN_DOWN; close(fd); return 0; }
    c->carrier_changes=link_attr("/sys/class/net/" WAN "/carrier_changes",UINT32_MAX);
    c->carrier=(int)link_attr("/sys/class/net/" WAN "/carrier",1);
    if(c->carrier==0) { c->reason=NO_CARRIER; close(fd); return 0; }
    if(ioctl(fd,SIOCGIFADDR,&r)<0) { rc=errno==EADDRNOTAVAIL?0:-1; if(!rc)c->reason=NO_IPV4; close(fd); return rc; }
    c->ip=((struct sockaddr_in*)&r.ifr_addr)->sin_addr;
    if(ioctl(fd,SIOCGIFNETMASK,&r)<0){close(fd);return -1;}
    c->mask=((struct sockaddr_in*)&r.ifr_netmask)->sin_addr;close(fd);
    /* Both the DHCP hook and static helper replace wan_time on a new
     * session. Never carry a successful sample across a same-IP rebind. */
    struct stat bound;
    if(!lstat(EVENT_DIR "/" BOUND_FILE,&bound)){
        if(!S_ISREG(bound.st_mode)||bound.st_uid!=0)return -1;
        c->epoch=(unsigned long long)bound.st_mtim.tv_sec*1000000000ULL+bound.st_mtim.tv_nsec;
        c->inode=bound.st_ino;
    }else if(errno!=ENOENT)return -1;
    if(!c->ip.s_addr) { c->reason=NO_IPV4; return 0; }
    f=fopen("/proc/net/route","r"); if(!f) return -1;
    rc=routes(f,&c->gateway); fclose(f);
    if(!rc)c->reason=NO_ROUTE;
    return rc;
}
static uint16_t checksum(const unsigned char *p,size_t n) {
    uint32_t sum=0;
    while(n>=2) {sum+=(uint32_t)p[0]*256+p[1];p+=2;n-=2;}
    if(n) sum+=(uint32_t)*p*256;
    while(sum>>16) sum=(sum&65535)+(sum>>16);
    return (uint16_t)~sum;
}
static int entropy(unsigned char *p,size_t n) {
    int fd=open("/dev/urandom",O_RDONLY|O_CLOEXEC); if(fd<0) return -1;
    while(n) {ssize_t k=read(fd,p,n); if(k<0&&errno==EINTR) continue; if(k<=0){close(fd);return -1;}p+=k;n-=(size_t)k;}
    close(fd);return 0;
}
static int match_reply(const unsigned char *b,size_t n,const unsigned char *sent,struct in_addr target,struct in_addr source) {
    size_t h;
    if(n<20||(b[0]>>4)!=4||b[9]!=IPPROTO_ICMP) return 0;
    h=(size_t)(b[0]&15)*4;
    if(h<20||n!=h+PACKET||memcmp(b+12,&target.s_addr,4)||memcmp(b+16,&source.s_addr,4)) return 0;
    return !b[h]&&!b[h+1]&&!checksum(b+h,PACKET)&&!memcmp(b+h+4,sent+4,PACKET-4);
}
/* 1 matching echo reply, 0 no matching reply before deadline, -1 local error. */
static int probe(const struct config *c,const char *target) {
    struct sockaddr_in local,remote; unsigned char msg[PACKET],buf[2048];
    int fd,rc=-1; uint16_t cs; long long end;
    memset(&local,0,sizeof local);memset(&remote,0,sizeof remote);
    local.sin_family=remote.sin_family=AF_INET;local.sin_addr=c->ip;
    if(inet_pton(AF_INET,target,&remote.sin_addr)!=1) return -1;
    fd=socket(AF_INET,SOCK_RAW|SOCK_CLOEXEC,IPPROTO_ICMP); if(fd<0) return -1;
    if(setsockopt(fd,SOL_SOCKET,SO_BINDTODEVICE,WAN,sizeof WAN)<0||bind(fd,(struct sockaddr*)&local,sizeof local)<0) goto out;
    memset(msg,0,sizeof msg);msg[0]=8;
    if(entropy(msg+4,sizeof msg-4)) goto out;
    cs=checksum(msg,sizeof msg);msg[2]=cs>>8;msg[3]=cs&255;
    if(sendto(fd,msg,sizeof msg,MSG_DONTWAIT,(struct sockaddr*)&remote,sizeof remote)!=(ssize_t)sizeof msg) goto out;
    end=now_ms(); if(end<0) goto out; end+=TIMEOUT_MS;
    for(;;) {
        struct pollfd p={fd,POLLIN,0}; long long now=now_ms(); ssize_t n; int k;
        if(now<0) break;
        if(now>=end){rc=0;break;}
        k=poll(&p,1,(int)(end-now));
        if(k<0&&errno==EINTR) continue;
        if(k<0) break;
        if(k==0){rc=0;break;}
        if(!(p.revents&POLLIN)) break;
        n=recv(fd,buf,sizeof buf,MSG_DONTWAIT);
        if(n<0&&(errno==EINTR||errno==EAGAIN)) continue;
        if(n<0) break;
        if(match_reply(buf,(size_t)n,msg,remote.sin_addr,c->ip)){rc=1;break;}
    }
out: close(fd);return rc;
}
static int classify(int configured,int first,int second,int unchanged) {
    if(configured<0||!unchanged) return UNKNOWN;
    if(!configured) return DOWN;
    if(first==1||second==1) return REACHABLE;
    return first==0&&second==0?UNVERIFIED:UNKNOWN;
}
static int open_dir(int writer) {
    int fd,created=0; struct stat st;
    if(writer){if(!mkdir(DIR,0755))created=1;else if(errno!=EEXIST)return -1;}
    fd=open(DIR,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return -1;
    if(fstat(fd,&st)||st.st_uid!=CACHE_OWNER||(st.st_mode&022)||(created&&fchmod(fd,0755))){close(fd);return -1;}
    return fd;
}
static int read_sample(int d,struct sample *s) {
    int fd=openat(d,CACHE,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK); struct stat st;
    char b[256],ip[16],gw[16],extra; ssize_t n;
    if(fd<0)return -1;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=CACHE_OWNER||(st.st_mode&022)||st.st_size<=0||st.st_size>=(off_t)sizeof b){close(fd);return -1;}
    n=read(fd,b,sizeof b-1);close(fd);if(n!=st.st_size)return -1;b[n]=0;
    if(sscanf(b,"%lld %u %15s %15s %d %lld %d %d %u %llu %llu %c",&s->when,&s->cfg.index,ip,gw,&s->cfg.carrier,&s->cfg.carrier_changes,&s->state,&s->target,
       &s->cfg.mask.s_addr,&s->cfg.epoch,&s->cfg.inode,&extra)!=11||
       inet_pton(AF_INET,ip,&s->cfg.ip)!=1||inet_pton(AF_INET,gw,&s->cfg.gateway)!=1||
       s->when<0||s->cfg.carrier < -1||s->cfg.carrier>1||s->cfg.carrier_changes < -1||s->cfg.carrier_changes>UINT32_MAX||s->state<UNKNOWN||s->state>UNVERIFIED||s->target<0||s->target>2||
       (s->state==REACHABLE)!=(s->target!=0))return -1;
    return 0;
}
static int write_sample(int d,const struct sample *s) {
    char name[64],ip[16],gw[16],b[256];int fd,n,ok=0;
    snprintf(name,sizeof name,"result.%ld",(long)getpid());
    if(!inet_ntop(AF_INET,&s->cfg.ip,ip,sizeof ip)||!inet_ntop(AF_INET,&s->cfg.gateway,gw,sizeof gw))return -1;
    n=snprintf(b,sizeof b,"%lld %u %s %s %d %lld %d %d %u %llu %llu\n",s->when,s->cfg.index,ip,gw,s->cfg.carrier,s->cfg.carrier_changes,s->state,s->target,
        s->cfg.mask.s_addr,s->cfg.epoch,s->cfg.inode);
    if(n<0||n>=(int)sizeof b)return -1;
    fd=openat(d,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0644);if(fd<0)return -1;
    if(fchmod(fd,0644)||write(fd,b,(size_t)n)!=n)ok=-1;
    if(close(fd))ok=-1;
    if(!ok&&renameat(d,name,d,CACHE))ok=-1;
    if(ok)unlinkat(d,name,0);
    return ok;
}
static int valid(const struct sample *s,const struct config *c,long long now,long long age) {
    return now>=s->when&&now-s->when<=age&&same(&s->cfg,c);
}
static void json(int st,int target,long long age,int reason) {
    const char *names[]={"unknown","down","reachable","unverified"};
    printf("{\"schema\":1,\"interface\":\"" WAN "\",\"state\":\"%s\",\"target\":",names[st]);
    if(target==1)fputs("\"1.1.1.1\"",stdout);
    else if(target==2)fputs("\"8.8.8.8\"",stdout);else fputs("null",stdout);
    fputs(",\"age_ms\":",stdout);if(age<0)fputs("null",stdout);else printf("%lld",age);
    if(st==DOWN){
        const char *reasons[]={ "not_configured","interface_missing","admin_down","no_carrier","no_ipv4","no_default_route" };
        printf(",\"reason\":\"%s\"",reasons[reason]);
    }
    puts("}");
}
static void status(void) {
    struct config c; struct sample s; long long now=now_ms();int k=config(&c),d;
    if(k<=0||now<0){json(k==0?DOWN:UNKNOWN,0,-1,c.reason);return;}
    d=open_dir(0);
    if(d<0){json(UNKNOWN,0,-1,NONE);return;}
    if(!read_sample(d,&s)&&valid(&s,&c,now,MAX_AGE*1000LL)&&s.state!=DOWN)json(s.state,s.target,now-s.when,NONE);
    else json(UNKNOWN,0,-1,NONE);
    close(d);
}
/* Arm before sampling. The existing R20 metadata files wake the sampler.
 * Kernels without inotify check local state once a second with the same cache. */
static int watch_events(void){
    int fd=inotify_init1(IN_NONBLOCK|IN_CLOEXEC);
    if(fd>=0&&inotify_add_watch(fd,EVENT_DIR,IN_CLOSE_WRITE|IN_DELETE|IN_MOVED_TO|IN_MOVED_FROM)<0){
        close(fd);return -1;
    }
    return fd;
}
static int wait_change(int fd,int limit){
    long long end=now_ms()+limit;
    struct pollfd p={fd,POLLIN,0};
    union {struct inotify_event align; char bytes[4096];} buf;
    for(;;){
        long long now=now_ms();
        if(now<0||now>=end)return 0;
        int n=poll(&p,1,(int)(end-now));
        if(n<0&&errno==EINTR)continue;
        if(!n)return 0;
        if(n<0||!(p.revents&POLLIN))return -1;
        ssize_t size=read(fd,buf.bytes,sizeof buf.bytes);
        if(size<0&&(errno==EINTR||errno==EAGAIN))continue;
        if(size<=0)return -1;
        for(ssize_t i=0;i<size;){
            const struct inotify_event *e=(const struct inotify_event*)(buf.bytes+i);
            if(e->mask&(IN_IGNORED|IN_UNMOUNT))return -1;
            if((e->mask&IN_Q_OVERFLOW)||(e->len&&(!strcmp(e->name,BOUND_FILE)||!strcmp(e->name,"udhcpc0.expires"))))return 1;
            i+=sizeof *e+e->len;
        }
    }
}
#include "wan-events.h"
static int update(int d,int *delay,struct in_addr *connected) {
    struct sample s,old;struct config after;int k,a=-1,b=-1,stable;
    memset(&s,0,sizeof s);s.when=now_ms();if(s.when<0)return -1;
    k=config(&s.cfg);
    *delay=INTERVAL*1000;
    if(k>=0&&!read_sample(d,&old)&&((k==1&&old.state!=DOWN)||(k==0&&old.state==DOWN))&&valid(&old,&s.cfg,s.when,*delay-1)){
        *delay-=(int)(s.when-old.when);return 0;
    }
    if(k==1){a=probe(&s.cfg,"1.1.1.1");if(a!=1)b=probe(&s.cfg,"8.8.8.8");}
    stable=k!=1||(config(&after)==1&&same(&s.cfg,&after));
    if(!stable){
        /* An address or session changed in flight. Drop the obsolete
         * result and sample the new configuration on the next turn. */
        *delay=100;
        return 0;
    }
    s.state=classify(k,a,b,stable);
    s.target=s.state==REACHABLE?(a==1?1:2):0;
    s.when=now_ms();if(s.when<0)return -1;
    if(write_sample(d,&s))return -1;
    wan_transition(connected,&s);
    return 0;
}
int main(int argc,char **argv) {
    int d;
    if(argc!=2){fprintf(stderr,"usage: %s --status | --watch\n",argv[0]);return 2;}
    if(!strcmp(argv[1],"--status")){status();return 0;}
    if(strcmp(argv[1],"--watch")||geteuid()!=0)return 2;
    d=open_dir(1);if(d<0||flock(d,LOCK_EX|LOCK_NB)){fputs("Cannot acquire monitor directory/lock\n",stderr);if(d>=0)close(d);return 1;}
    struct in_addr connected={0};
    struct sample prev;
    if(!read_sample(d,&prev)&&prev.state==REACHABLE)connected=prev.cfg.ip;
    int events=watch_events();
    for(;;){
        int delay;
        if(update(d,&delay,&connected)){fputs("WAN sample could not be cached\n",stderr);close(d);return 1;}
        if(events<0)poll(NULL,0,delay<1000?delay:1000);
        else if(wait_change(events,delay)<0){close(events);events=-1;}
    }
}
