/* SPDX-License-Identifier: MIT
 * Resolve fixed configuration keys through the same locked v8 reader as
 * leases and reservations. Writes still use the original NVRAM command. */
#include "../nvram/defaults.inc"
#include <sys/wait.h>
#ifndef NVRAM_CLI
#define NVRAM_CLI "/rehost/bin/nvram"
#endif
static const char *config_default(const char *key){
    for(size_t i=0;i<sizeof factory/sizeof factory[0];++i)
        if(!strcmp(key,factory[i].key))return factory[i].missing?NULL:factory[i].val;
    return NULL;
}
/* Each group lives for one call. Never cache values across a write,
 * a commit, a rollback, or a request. Bit i describes output row i. */
static unsigned config_collect(unsigned count,const unsigned ids[],char values[][64]){
    static const char *const names[]={"log_filter","wan_proto","lan_proto","wan_dns_sel","wan_hwaddr_sel","lan_ipaddr","lan_netmask","dhcp_start","dhcp_end","wan_dns1_pri","wan_dns1_sec","wan_dns","wan_dns1","dhcp_dns","friendly_name","wps_device_name","wsc_friendlyname","wan_hostname","wan_domain","wan_hwaddr2","wan_ipaddr","wan_netmask","wan_gateway"};
    const char *keys[12];
    if(!count||count>sizeof keys/sizeof keys[0])return 0;
    for(unsigned i=0;i<count;i++){
        if(ids[i]>=sizeof names/sizeof names[0])return 0;
        keys[i]=names[ids[i]];
    }
    unsigned deleted=0,invalid=0,valid=0;
    int seen=nv_scan(count,keys,sizeof values[0],values,&deleted,&invalid);
    if(seen<0)return 0;
    for(unsigned i=0;i<count;i++){
        unsigned bit=1u<<i;
        if(invalid&bit)continue;
        const char *v=!(seen&bit)?config_default(keys[i]):(deleted&bit)?NULL:values[i];
        /* Preserve the legacy 64-byte pipe limit and nine required keys. */
        if(!v&&ids[i]<9)continue;
        if(!v)v="";
        if(strlen(v)>62||strpbrk(v,"\r\n"))continue;
        if(v!=values[i])strcpy(values[i],v);
        valid|=bit;
    }
    return valid;
}
static int config_get(unsigned key,char out[64]){
    char value[1][64];
    if(!config_collect(1,&key,value))return 0;
    strcpy(out,value[0]);
    return 1;
}
struct lan_pool { unsigned enabled,first,last; };
static int lan_address(const char *v,unsigned *out){
    unsigned char a[4];
    if(inet_pton(AF_INET,v,a)!=1||!lan_local(a))return 0;
    *out=lan_word(a);return 1;
}
static int pool_range(struct lan_pool *p,const char *ip,const char *mask,
                      const char *first,const char *last){
    return !strcmp(ip,lan_now.address)&&!strcmp(mask,lan_now.netmask)&&
        lan_address(first,&p->first)&&lan_address(last,&p->last)&&
        lan_span(&lan_now,p->first,p->last);
}
static int pool_settings(struct lan_pool *p,const char *mode,const char *ip,
                         const char *mask,const char *first,const char *last){
    if(!mode||!ip||!mask||!first||!last||(strcmp(mode,"dhcp")&&strcmp(mode,"static")))return 0;
    p->enabled=!strcmp(mode,"dhcp");
    return pool_range(p,ip,mask,first,last);
}
/* Capture the optional label with its pool. Pool-only checks must
 * still work with an unreadable label. No snapshot survives the call. */
static int lan_pool_read(struct lan_pool *p,char *name){
    static const unsigned keys[]={2,5,6,7,8,14};
    unsigned n=name?6:5;
    char v[6][64];
    if(config_collect(n,keys,v)!=(1u<<n)-1||
       !pool_settings(p,v[0],v[1],v[2],v[3],v[4]))return 0;
    if(name)strcpy(name,v[5]);
    return 1;
}
static int lan_pool_get(struct lan_pool *p){
    return lan_pool_read(p,NULL);
}
#ifdef WNDR_NETWORK
static int network_ready(void);
#endif
static int config_read(FILE *out){
    /* The DHCP mode appears twice in the reply. Both uses share row 2. */
    static const unsigned ids[]={0,1,2,3,4,5,6,7,8,
#ifdef WNDR_MANAGED
        14,17,18
#endif
    };
    enum { NREPLY=sizeof ids/sizeof ids[0] };
    char fields[NREPLY][64];
    const char *value[NREPLY];
    unsigned valid=config_collect(NREPLY,ids,fields);
    for(unsigned i=0;i<NREPLY;i++)value[i]=(valid&(1u<<i))?fields[i]:NULL;
    const char *v=value[0];
    unsigned long n;char *end;
    fputs("{\"schema\":1,\"log_filter\":",out);
    int ok=v&&v[0]&&strspn(v,"0123456789")==strlen(v);
    if(ok){errno=0;n=strtoul(v,&end,10);ok=!errno&&!*end&&n<=0xffffffffUL;}
    if(ok)fprintf(out,"%lu",n);else fputs("null",out);
    fputs(",\"wan_proto\":",out);
    v=value[1];
    if(v&&(!strcmp(v,"dhcp")||!strcmp(v,"static")))fprintf(out,"\"%s\"",v);
    else fputs("null",out);
    fputs(",\"lan_dhcp_configured\":",out);
    v=value[2];
    if(v&&(!strcmp(v,"dhcp")||!strcmp(v,"static")))fputs(!strcmp(v,"dhcp")?"true":"false",out);
    else fputs("null",out);
    fputs(",\"wan_dns_sel\":",out);
    v=value[3];
    if(v&&(!strcmp(v,"0")||!strcmp(v,"1")))fprintf(out,"\"%s\"",v);
    else fputs("null",out);
    fputs(",\"wan_hwaddr_sel\":",out);
    v=value[4];
    if(v&&(!strcmp(v,"0")||!strcmp(v,"1")||!strcmp(v,"2")))fprintf(out,"\"%s\"",v);
    else fputs("null",out);
#ifdef WNDR_NETWORK
    fprintf(out,",\"dns_editable\":%s",network_ready()?"true":"false");
#endif
#ifdef WNDR_MANAGED
    fputs(",\"managed\":true,\"isp\":{\"gateway\":\"" ISP_GATEWAY "\",\"netmask\":\"" ISP_MASK
          "\",\"dns\":\"" ISP_DNS "\"}",out);
    const char *labels[]={"device_name","account_name","domain_name"};
    for(unsigned i=0;i<3;i++){
        fprintf(out,",\"%s\":",labels[i]);
        v=value[9+i];
        if(v&&strspn(v,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_.")==strlen(v))
            fprintf(out,"\"%s\"",v);
        else fputs("null",out);
    }
#endif
    fprintf(out,",\"lan_ip\":\"%s\",\"lan_mask\":\"%s\"",lan_now.address,lan_now.netmask);
    struct lan_pool pool;
    fputs(",\"lan_pool\":",out);
    if(pool_settings(&pool,value[2],value[5],value[6],value[7],value[8])){
        char start[16],end[16];
        lan_text(pool.first,start);lan_text(pool.last,end);
        fprintf(out,"{\"enabled\":%s,",pool.enabled?"true":"false");
        /* Keep the established numeric reply for old short ranges only. */
        if(!(((pool.first^lan_now.ip)|(pool.last^lan_now.ip))>>8)&&(pool.first&255)>0&&(pool.last&255)<255)
            fprintf(out,"\"first\":%u,\"last\":%u}",pool.first&255,pool.last&255);
        else fprintf(out,"\"first\":\"%s\",\"last\":\"%s\"}",start,end);
        fprintf(out,",\"lan_start\":\"%s\",\"lan_end\":\"%s\"",start,end);
    }
    else fputs("null",out);
    fputc('}',out);return 0;
}
