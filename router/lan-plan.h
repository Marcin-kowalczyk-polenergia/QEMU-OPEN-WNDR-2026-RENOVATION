/* SPDX-License-Identifier: MIT
 * br0 is authoritative for the running profile. The committed profile is
 * checked separately before assigning an address at boot. No /24 assumption
 * in routing, dynamic ranges or reservations. Arithmetic uses host order.
 */
#pragma once
#ifndef WNDR_LAN_PORT
#error "Include the local lan-plan.h selector"
#endif
#include <arpa/inet.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
struct lan_plan {
    uint32_t ip,mask;
    char address[16],netmask[16],authority[24];
};
static struct lan_plan lan_now;
static inline int lan_parse(struct lan_plan *p,const char *ip,const char *mask){
    struct in_addr a,m;
    if(!ip || !mask || inet_pton(AF_INET,ip,&a)!=1 || inet_pton(AF_INET,mask,&m)!=1)return 0;
    uint32_t v=ntohl(a.s_addr),bits=ntohl(m.s_addr),hosts=~bits;
    if(hosts<3 || (hosts&(hosts+1)) || !(v&hosts) || (v&hosts)==hosts)return 0;
    uint32_t lo=v&bits,hi=lo|hosts;
    if(!((lo>=0x0a000000u&&hi<=0x0affffffu)||
         (lo>=0xac100000u&&hi<=0xac1fffffu)||
         (lo>=0xc0a80000u&&hi<=0xc0a8ffffu)))return 0;
    p->ip=v;p->mask=bits;
    if(!inet_ntop(AF_INET,&a,p->address,16)||!inet_ntop(AF_INET,&m,p->netmask,16))return 0;
    snprintf(p->authority,sizeof p->authority,"%s:" WNDR_LAN_PORT,p->address);
    return 1;
}
static inline int lan_overlap(const struct lan_plan *p,const char *ip,const char *mask){
    struct in_addr a,m;
    if(inet_pton(AF_INET,ip,&a)!=1||inet_pton(AF_INET,mask,&m)!=1)return 1;
    return !((p->ip^ntohl(a.s_addr)) & p->mask & ntohl(m.s_addr));
}
static inline uint32_t lan_word(const unsigned char *a){
    uint32_t v;
    memcpy(&v,a,4);
    return ntohl(v);
}
static inline void lan_put(unsigned char *a,uint32_t v){
    v=htonl(v);
    memcpy(a,&v,4);
}
static inline const char *lan_text(uint32_t v,char buf[16]){
    v=htonl(v);
    return inet_ntop(AF_INET,&v,buf,16);
}
static inline int lan_client(const struct lan_plan *p,uint32_t a){
    return a!=p->ip && !((a^p->ip)&p->mask) && (a&~p->mask) && (a&~p->mask)!=~p->mask;
}
static inline int lan_span(const struct lan_plan *p,uint32_t x,uint32_t y){
    return x<=y&&lan_client(p,x)&&lan_client(p,y)&&(p->ip<x||p->ip>y);
}
static inline int lan_local(const unsigned char *a){
    return lan_client(&lan_now,lan_word(a));
}
/* Keep addresses when networks overlap. Never fold a high host into a smaller network. */
static inline int lan_move(const struct lan_plan *old,const struct lan_plan *next,unsigned char *a){
    uint32_t v=lan_word(a),host=v&~old->mask;
    if(!lan_client(old,v))return 0;
    if(((old->ip^next->ip)&old->mask&next->mask)!=0){
        if(host>~next->mask)return 0;
        v=(next->ip&next->mask)|host;
    }
    if(!lan_client(next,v))return 0;
    lan_put(a,v);
    return 1;
}
static inline int lan_live(void){
    struct ifreq r={.ifr_name="br0"};
    char address[16],mask[16];
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    if(fd<0)return 0;
    int ok=!ioctl(fd,SIOCGIFADDR,&r) &&
        inet_ntop(AF_INET,&((struct sockaddr_in*)&r.ifr_addr)->sin_addr,address,16) &&
        !ioctl(fd,SIOCGIFNETMASK,&r) &&
        inet_ntop(AF_INET,&((struct sockaddr_in*)&r.ifr_netmask)->sin_addr,mask,16);
    close(fd);
    return ok&&lan_parse(&lan_now,address,mask);
}
