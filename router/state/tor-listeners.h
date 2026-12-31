/* SPDX-License-Identifier: MIT
 * Distinguish both SOCKS bindings. Never count wildcard, unrelated or
 * unexpected IPv6 listeners as a working LAN proxy. Control is Unix-only. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
enum { LAN_SOCKS=1, LAN_HTTP=2, LOCAL_SOCKS=4, UNEXPECTED=8, ALL_PROXY_PORTS=7 };

static int tor_table(const char *path,int ipv6,unsigned *bits){
    *bits=0;
    FILE *f=fopen(path,"r");
    if(!f)return ipv6&&errno==ENOENT;
    unsigned port,state;
    char line[512],addr[33];
    int ok=fgets(line,sizeof line,f)&&strstr(line,"local_address");
    while(ok&&fgets(line,sizeof line,f)){
        unsigned uid,ip,bit=UNEXPECTED;
        if(!strchr(line,'\n')||
           sscanf(line,"%*u: %32[0-9A-Fa-f]:%4x %*s %2x %*s %*s %*s %u",
                  addr,&port,&state,&uid)!=4||strlen(addr)!=(ipv6?32u:8u)){
            ok=0;break;
        }
        if(state!=10||(port!=9048&&port!=9049&&port!=9051))continue;
        if(!ipv6&&sscanf(addr,"%8x",&ip)==1){
            ip=ntohl(ip);
            if(port==9048&&uid==TOR_UID){
                if(ip==lan_now.ip)bit=LAN_SOCKS;
                if(ip==INADDR_LOOPBACK)bit=LOCAL_SOCKS;
            }
            if(port==9049&&uid==PROXY_UID&&ip==lan_now.ip)bit=LAN_HTTP;
        }
        if(*bits&bit)*bits|=UNEXPECTED;
        *bits|=bit;
    }
    ok=ok&&!ferror(f);fclose(f);return ok;
}
static unsigned tcp4_mask,tcp6_mask;
static int tor_listeners(unsigned *mask){
    int a=tor_table(STATE_ROOT "/proc/net/tcp",0,&tcp4_mask);
    int b=tor_table(STATE_ROOT "/proc/net/tcp6",1,&tcp6_mask);
    *mask=tcp4_mask|tcp6_mask;
    return a&&b;
}
static int proxy_local(unsigned procs,unsigned ports){
    return !proxy_conflict&&(procs&PROC_TOR_GROUP)==PROC_TOR_GROUP&&ports==ALL_PROXY_PORTS;
}
