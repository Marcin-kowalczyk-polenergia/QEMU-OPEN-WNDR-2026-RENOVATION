/* SPDX-License-Identifier: MIT
 * Fixed, read-only view of the R08/R14 NVRAM v8 active banks.
 * No defaults, commands, arbitrary keys, file creation or data mutation.
 * Included by router-control.c; standalone fixture test uses same reader. */
#include <arpa/inet.h>
#include "nv-store.h"
#ifndef DHCP_EXPIRY
#define DHCP_EXPIRY "/tmp/udhcpc0.expires"
#endif
static long nv_number(const char *p) {
    long v=0;
    if(!p||!*p)return -1;
    for(;*p;p++){
        if(*p<'0'||*p>'9'||v>214748364L||
           (v==214748364L&&*p>'7'))return -1;
        v=v*10+(*p-'0');
    }
    return v>0?v:-1;
}
static long nv_expiry(void) {
    int fd=nv_open(DHCP_EXPIRY,0);char b[40];long r=-1;
    if(fd<0)return -1;
    ssize_t n=read(fd,b,sizeof b-1);
    if(n>0&&n<(ssize_t)sizeof b-1){
        char extra; if(read(fd,&extra,1)==0 && !memchr(b,0,(size_t)n)){
            if(b[n-1]=='\n')n--;
            b[n]=0;r=nv_number(b);
        }
    }
    close(fd);return r;
}
static int nv_ip(const char *v,char out[INET_ADDRSTRLEN]){
    struct in_addr a;char token[INET_ADDRSTRLEN];
    while(*v==' '||*v=='\t')v++;
    size_t n=strlen(v);while(n&&(v[n-1]==' '||v[n-1]=='\t'))n--;
    if(!n||n>=sizeof token)return 0;
    memcpy(token,v,n);token[n]=0;
    return inet_pton(AF_INET,token,&a)==1 && a.s_addr!=0 &&
           a.s_addr!=htonl(INADDR_BROADCAST) &&
           inet_ntop(AF_INET,&a,out,INET_ADDRSTRLEN)!=NULL;
}
/* Apply and Connection Status must use the same lease rules. The default
 * profile may exist only in the firmware defaults until the first Apply. */
#ifdef WNDR_MANAGED
static int config_get(unsigned key,char out[64]);
#endif
struct wan_lease {
    char ip[INET_ADDRSTRLEN],server[INET_ADDRSTRLEN],mode[64];
    long duration,expiry;
};
static const char *read_wan_lease(struct wan_lease *v){
    static const char *const keys[]={"dhcp_serv_ip","wan_ipaddr","wan_lease"
#ifdef WNDR_MANAGED
        ,"wan_proto"
#endif
    };
    enum { count=sizeof keys/sizeof keys[0] };
    char values[count][64];
    memset(v,0,sizeof *v);
    long before=nv_expiry();
    int seen=nv_fields(count,keys,sizeof values[0],values);
    if(seen<0)return "lease_store";
#ifdef WNDR_MANAGED
    if(seen&8)strcpy(v->mode,values[3]);
    else if(!config_get(1,v->mode))v->mode[0]=0;
#endif
    if(before<0||before!=nv_expiry())return "lease_expiry";
    v->expiry=before;
    v->duration=nv_number(values[2]);
    if(v->duration<=0||v->duration>before)return "lease_duration";
    if(!nv_ip(values[1],v->ip))return "lease_address";
    /* Option 54 is never guessed from the default route. */
    if(!nv_ip(values[0],v->server))v->server[0]=0;
    return NULL;
}
#ifdef WNDR_MANAGED
#include "components/broadcom/wan.h"
#endif
static int dhcp_read(FILE *out) {
    struct wan_lease v;
    int have=read_wan_lease(&v)==NULL;
    fputs("{\"schema\":1",out);
#ifdef WNDR_MANAGED
    int known=!strcmp(v.mode,"dhcp")||!strcmp(v.mode,"static");
    fprintf(out,",\"managed\":true,\"wan_proto\":\"%s\"",known?v.mode:"unknown");
    have=have&&!strcmp(v.mode,"dhcp");
    bcm_wan_lease(out,v.mode,have,v.expiry,v.duration);
#endif
    if(have){
        fprintf(out,",\"wan_ipv4\":\"%s\",\"lease_expiry_uptime_s\":%ld,\"lease_duration_s\":%ld,\"dhcp_server\":",v.ip,v.expiry,v.duration);
        if(*v.server)fprintf(out,"\"%s\"}",v.server);
        else fputs("null}",out);
    }else fputs(",\"wan_ipv4\":null,\"lease_expiry_uptime_s\":null,\"lease_duration_s\":null,\"dhcp_server\":null}",out);
    return 0;
}
