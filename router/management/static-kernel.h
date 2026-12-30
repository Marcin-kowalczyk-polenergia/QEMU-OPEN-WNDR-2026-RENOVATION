/* SPDX-License-Identifier: MIT
 * The separate Broadcom
 * interface.inc carries its original grant. No outgoing shell commands. */
#include <net/route.h>
#ifndef __mips__
#error This controller is for the MIPS guest
#endif
#define SR_DEVICE "br0"
#define sin_addr(sa) (((struct sockaddr_in *)(sa))->sin_addr)
#include "interface.inc"
#undef sin_addr

/* Linux displays destination/mask/gateway as network-order words in host hex.
 * 1 = sole matching path, 0 = prefix absent, 2 = conflict, -1 = unreadable. */
static int sr_lookup(const struct sr_row *r){
    FILE *f=fopen("/proc/net/route","r");
    if(!f)return -1;
    char line[512],dev[32];
    int match=0,ok=fgets(line,sizeof line,f)!=NULL;
    while(ok&&fgets(line,sizeof line,f)){
        unsigned d,g,flags,metric,m;
        if(!strchr(line,'\n')||sscanf(line,"%31s %x %x %x %*u %*u %u %x",dev,&d,&g,&flags,&metric,&m)!=6){
            ok=0;break;
        }
        if(d!=htonl(lan_word(r->dest))||m!=htonl(lan_word(r->mask)))continue;
        if(match||strcmp(dev,SR_DEVICE)||g!=htonl(lan_word(r->via))||metric!=r->metric||
           (flags&(RTF_UP|RTF_GATEWAY|RTF_REJECT))!=(RTF_UP|RTF_GATEWAY))match=2;
        else match=1;
    }
    if(ferror(f))ok=0;
    fclose(f);
    return ok?match:-1;
}

static int sr_ioctl(const struct sr_row *r,int add){
    char dest[16],mask[16],gateway[16];
    if(!inet_ntop(AF_INET,r->dest,dest,sizeof dest)||!inet_ntop(AF_INET,r->mask,mask,sizeof mask)||
       !inet_ntop(AF_INET,r->via,gateway,sizeof gateway))return 0;
    /* The legacy IPv4 ioctl encodes a nonzero priority as metric + 1. */
    return !(add?route_add:route_del)(SR_DEVICE,r->metric+1,dest,gateway,mask);
}
