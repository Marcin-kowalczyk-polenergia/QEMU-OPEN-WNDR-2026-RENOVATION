/* IPv4 DNS selection for an existing DHCP WAN. Preserve wan_dns, which
   belongs to the lease. A bad lease or unknown script blocks any edit. */
#define RESOLVER STATE_ROOT "/tmp/resolv.conf"
#define LAN_CONF STATE_ROOT "/tmp/rehost-udhcpd.conf"
struct dns_values {char manual[64],configured[64],advertised[64],learned[64];};
static int dns_list(const struct dns_values *v,char list[2][16]){
    char copy[128],*save=NULL;
    if(v->manual[0]=='1'&&!*v->configured){
        /* An existing stage 3d installation may have just the two HTML
         * fields saved. Use those only until the next explicit Apply. */
        char a[64],b[64];
        if(!config_get(9,a)||!config_get(10,b)||!dns_ip(a))return 0;
        snprintf(copy,sizeof copy,"%s %s",a,!strcmp(b,"0.0.0.0")?"":b);
    }else strcpy(copy,v->manual[0]=='1'?v->configured:v->learned);
    list[0][0]=list[1][0]=0;
    unsigned n=0;
    for(char *s=strtok_r(copy," ",&save);s;s=strtok_r(NULL," ",&save)){
        if(n==2||!dns_ip(s)||strlen(s)>=16)return 0;
        strcpy(list[n++],s);
    }
    return n&&strcmp(list[0],list[1]);
}
static int dns_active(const struct lan_pool *pool,char list[2][16]){
    char lan[128],res[128],buf[STORE_LIMIT+1];size_t n;
    snprintf(lan,sizeof lan,"\noption dns %s%s%s\n",list[0],*list[1]?" ":"",list[1]);
    snprintf(res,sizeof res,"nameserver %s\n%s%s%s",list[0],*list[1]?"nameserver ":"",list[1],*list[1]?"\n":"");
    if(pool->enabled){
        if(saved_read(LAN_CONF,buf,STORE_LIMIT,&n,0)!=1)return 0;
        buf[n]=0;
        if(!strstr(buf,lan))return 0;
    }
    return saved_read(RESOLVER,buf,STORE_LIMIT,&n,0)==1&&n==strlen(res)&&!memcmp(res,buf,n);
}
