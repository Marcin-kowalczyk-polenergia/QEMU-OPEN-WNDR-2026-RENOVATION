/* SPDX-License-Identifier: MIT
 * One read for the internal LAN startup check. The shell receives only a
 * finished udhcpd file, or "off". It never interprets stored strings. */
static int dns_ip(const char *s){
    unsigned char ip[4];
    return inet_pton(AF_INET,s,ip)==1&&ip[0]&&ip[0]<224&&ip[0]!=127;
}

/* Keep the legacy order of preference. A combined manual entry outranks
 * separate fields. A bad manual entry leaves the learned list alone. */
static int lan_manual(char out[32],char *combined,char *primary,char *secondary){
    char *save=NULL;
    const char *one=NULL,*two=NULL;
    char *fields[]={combined,primary,secondary};
    unsigned from=*combined?0:1,until=from?3:1;
    for(unsigned i=from;i<until;i++){
        if(i==2&&!strcmp(fields[i],"0.0.0.0"))continue;
        for(char *p=strtok_r(fields[i]," ",&save);p;p=strtok_r(NULL," ",&save)){
            if(!dns_ip(p))return 0;
            if(!one)one=p;
            else if(two||!strcmp(one,p))return 0;
            else two=p;
        }
    }
    if(!one)return 0;
    int n=snprintf(out,32,"%s%s%s",one,two?" ":"",two?two:"");
    return n>0&&n<32;
}

static const char *lan_learned(char *s){
    /* Match ash's space splitting and joining, including an empty lease. */
    char *out=s;
    int space=0;
    for(char *p=s;*p;p++){
        if(*p==' '){space=out!=s;continue;}
        if((*p<'0'||*p>'9')&&*p!='.')return ISP_DNS;
        if(space)*out++=' ';
        space=0;
        *out++=*p;
    }
    *out=0;
    return *s?s:ISP_DNS;
}

static int lan_start_file(FILE *out){
    enum { MODE,ADDR,MASK,FIRST,LAST,LEASE,LEARNED,MANUAL,PAIR,DNS1,DNS2,DOMAIN,NKEYS };
    static const char *const keys[]={
        "lan_proto","lan_ipaddr","lan_netmask","dhcp_start","dhcp_end","lan_lease",
        "wan_dns","wan_dns_sel","wan_dns1","wan_dns1_pri","wan_dns1_sec","wan_domain"
    };
    /* Read full v8 values. An unused legacy field must not truncate an
     * unrelated active value. This storage exists only for this invocation. */
    char v[NKEYS][NV_BANK-4];
    int seen=nv_snapshot(NKEYS,keys,sizeof v[0],v,NULL);
    if(seen<0)return 0;
    for(unsigned i=0;i<NKEYS;i++){
        if(seen&(1u<<i))continue;
        const char *def=config_default(keys[i]);
        if(def){
            if(strlen(def)>=sizeof v[i])return 0;
            strcpy(v[i],def);
        }
    }
    /* A deleted mode has no value and suppresses its factory default. */
    if(strcmp(v[MODE],"dhcp"))return fputs("off\n",out)>=0;
    struct lan_pool pool;
    if(!lan_live()||!pool_range(&pool,v[ADDR],v[MASK],v[FIRST],v[LAST]))return 0;
    const char *lease=v[LEASE],*domain=v[DOMAIN];
    if(!*lease||*lease=='0'||strlen(lease)>9||lease[strspn(lease,"0123456789")]||
       strtoul(lease,NULL,10)<60)return 0;
    if(domain[strspn(domain,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")])return 0;
    char manual[32];
    const char *dns=lan_learned(v[LEARNED]);
    if(!strcmp(v[MANUAL],"1")&&lan_manual(manual,v[PAIR],v[DNS1],v[DNS2]))dns=manual;
    unsigned slots=!strncmp(v[MASK],"255.255.255.",12)?253:
                   !strcmp(v[MASK],"255.255.254.0")?509:1024;
    return fprintf(out,"start %s\nend %s\ninterface br0\nmax_leases %u\n"
                   "remaining yes\nauto_time 10\nlease_file /tmp/udhcpd.leases\n"
                   "pidfile /tmp/rehost-udhcpd.pid\noption subnet %s\noption router %s\n"
                   "option dns %s\noption lease %s\n%s%s%s",
                   v[FIRST],v[LAST],slots,v[MASK],v[ADDR],dns,lease,
                   *domain?"option domain ":"",domain,*domain?"\n":"")>0;
}

