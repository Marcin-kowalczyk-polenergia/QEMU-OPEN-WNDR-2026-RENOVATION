/* SPDX-License-Identifier: MIT
 * Typed transactions for the boot-integrated image. PID 1 and Apply
 * share a synchronous WAN helper, the firmware DHCP client and NVRAM CLI. */
#include <net/if.h>
#include <sys/ioctl.h>
#include <ctype.h>

/* Only compile-time stage names cross the relay. Do not copy NVRAM values,
 * command output or user-supplied text into the error response. */
static const char *failed_at="preflight", *restoration="unchanged";
static int failed(const char *step){failed_at=step;return 0;}
static int label_ok(const char *v,size_t limit,int domain){
    size_t n=strlen(v);
    if(!n||n>limit||!isalnum((unsigned char)v[0])||!isalnum((unsigned char)v[n-1]))return 0;
    for(size_t i=1;i<n;i++){
        if(isalnum((unsigned char)v[i])||v[i]=='-')continue;
        if(!domain||v[i]!='.'||!isalnum((unsigned char)v[i-1])||!isalnum((unsigned char)v[i+1]))return 0;
    }
    return 1;
}
static int padded(const unsigned char *p,size_t n){
    size_t len=strnlen((const char*)p,n);
    if(len>=n)return 0;
    for(;len<n;len++)if(p[len])return 0;
    return 1;
}
static int set_key(unsigned id,const char *name,const char *v){
    char arg[112],got[64];
    int n=snprintf(arg,sizeof arg,"%s=%s",name,v);
    return n>0&&(size_t)n<sizeof arg&&run_fixed(NVRAM_CLI,"set",arg,3)&&
        config_get(id,got)&&!strcmp(got,v);
}
static int set_name(const char *v){
    char readback[128];
    return !sethostname(v,strlen(v))&&!gethostname(readback,sizeof readback)&&!strcmp(v,readback);
}
static int seed_lan(void){
    struct reservations s={0};
    char buf[STORE_LIMIT],name[64];
    if(!rs_load(&s))return 0;
    size_t n=rs_render(&s,buf);
    if(!saved_write(STATE_ROOT "/tmp",RS_RUNTIME,buf,n))return 0;
    return config_get(14,name)&&(!*name||(label_ok(name,12,0)&&set_name(name)));
}
static int lan_settings(const unsigned char *p){
    const char *names[]={"friendly_name","wps_device_name","wsc_friendlyname"};
    const char *name=(const char*)p+3;
    struct lan_pool pool={p[0],lan_word(p+24),lan_word(p+28)},old;
    char previous[3][64],host[128];
    if(!padded(p+3,13)||!label_ok(name,12,0)||pool.enabled>1||!lan_span(&lan_now,pool.first,pool.last)||!disk_ok()||!lan_pool_get(&old)||
       gethostname(host,sizeof host))return 0;
    for(unsigned i=0;i<3;i++)if(!config_get(14+i,previous[i]))return 0;
    failed_at="hostname";
    int ok=set_name(name);
    for(unsigned i=0;ok&&i<3;i++)ok=set_key(14+i,names[i],name);
    if(ok)failed_at="lan_apply";
    /* pool_apply commits the staged name too when it changes the pool. */
    if(ok){
        if(pool_equal(&old,&pool)&&pool_runtime_matches(&pool))ok=nvram_commit_verified();
        else ok=pool_apply(&pool);
    }
    if(ok)return 1;
    int restored=set_name(host);
    for(unsigned i=0;i<3;i++)if(!set_key(14+i,names[i],previous[i]))restored=0;
    restoration=restored&&pool_runtime_matches(&old)&&nvram_commit_verified()?"restored":"incomplete";
    return 0;
}

enum {PROTO,MANUAL,CLONE,DNSLIST,LAN_DNS,HOST,DOMAIN,MAC,ADDR,MASK,GATEWAY,COUNT_KEYS};
struct profile { char v[COUNT_KEYS][64]; };
static int sr_compatible(const struct lan_plan*,const struct profile*);
static const unsigned index_key[]={1,3,4,12,13,17,18,19,20,21,22};
static const char *const key_name[]={"wan_proto","wan_dns_sel","wan_hwaddr_sel","wan_dns1","dhcp_dns",
    "wan_hostname","wan_domain","wan_hwaddr2","wan_ipaddr","wan_netmask","wan_gateway"};
static int read_profile(struct profile *s){
    if(config_collect(COUNT_KEYS,index_key,s->v)!=(1u<<COUNT_KEYS)-1)return 0;
    return !strcmp(s->v[PROTO],"dhcp")||!strcmp(s->v[PROTO],"static");
}
/* Match the typed form again in the guest, including on cold boot.
 * Addresses are host-order numbers only for the subnet arithmetic. */
static int wan_triplet(const char *addr,const char *netmask,const char *gateway){
    struct in_addr a,m,g;
    if(inet_pton(AF_INET,addr,&a)!=1||inet_pton(AF_INET,netmask,&m)!=1||inet_pton(AF_INET,gateway,&g)!=1)return 0;
    uint32_t ip=ntohl(a.s_addr),mask=ntohl(m.s_addr),gw=ntohl(g.s_addr),hosts=~mask;
    if(!mask||hosts<3||(hosts&(hosts+1))||ip==gw||((ip^gw)&mask))return 0;
    if(!(ip>>24)||(ip>>24)==127||(ip>>24)>=224||!(gw>>24)||(gw>>24)==127||(gw>>24)>=224)return 0;
    if(!(ip&hosts)||(ip&hosts)==hosts||!(gw&hosts)||(gw&hosts)==hosts)return 0;
    /* Compare using the shorter prefix to catch both subnets and supernets. */
    uint32_t common=mask&lan_now.mask;
    if(!((ip^lan_now.ip)&common))return 0;
    return a.s_addr!=inet_addr(ISP_DNS)&&a.s_addr!=inet_addr(ISP_GATEWAY);
}
static int interface_ip(char ip[16],char mask[16]){
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    if(fd<0)return 0;
    struct ifreq r={0};
    strcpy(r.ifr_name,"eth1");ip[0]=mask[0]=0;
    int ok;
    if(ioctl(fd,SIOCGIFADDR,&r))ok=errno==EADDRNOTAVAIL;
    else ok=inet_ntop(AF_INET,&((struct sockaddr_in*)&r.ifr_addr)->sin_addr,ip,16)&&
        !ioctl(fd,SIOCGIFNETMASK,&r)&&inet_ntop(AF_INET,&((struct sockaddr_in*)&r.ifr_netmask)->sin_addr,mask,16);
    close(fd);return ok;
}
static int live_route(const char *expected){
    int up=expected!=NULL;
    FILE *f=fopen(STATE_ROOT "/proc/net/route","r");if(!f)return 0;
    char line[512],dev[32];unsigned dest,gw,flags,mask;
    int count=0,correct=0;
    while(fgets(line,sizeof line,f)){
        if(sscanf(line,"%31s %x %x %x %*u %*u %*u %x",dev,&dest,&gw,&flags,&mask)!=5||
           dest||mask||!(flags&1)||strcmp(dev,"eth1"))continue;
        count++;
        if((flags&2)&&!(flags&0x200)&&expected&&gw==inet_addr(expected))correct++;
    }
    int ok=!ferror(f)&&count==up&&correct==up;
    fclose(f);return ok;
}
static int forwarding(int up){
    FILE *f=fopen(STATE_ROOT "/proc/sys/net/ipv4/ip_forward","r");
    if(!f)return 0;
    int ok=fgetc(f)==(up?'1':'0');
    fclose(f);return ok;
}
static int offline_route(void){return live_route(NULL)&&forwarding(0);}
static const char *wan_problem(const struct profile *fixed){
    char ip[16],mask[16];
    const char *gateway=fixed?fixed->v[GATEWAY]:ISP_GATEWAY;
    if(!interface_ip(ip,mask)||!*ip||(fixed&&strcmp(fixed->v[ADDR],ip)))return "wan_ipaddr";
    if(strcmp(mask,fixed?fixed->v[MASK]:ISP_MASK))return "wan_netmask";
    if(!wan_triplet(ip,mask,gateway))return "wan_ipaddr";
    if(!live_route(gateway))return "wan_gateway";
    if(!forwarding(1))return "forwarding";
    if(fixed){
        struct stat st;
        if(!lstat(DHCP_EXPIRY,&st)||errno!=ENOENT)return "lease_expiry";
        return NULL;
    }
    struct wan_lease v;
    const char *issue=read_wan_lease(&v);
    if(issue)return issue;
    if(strcmp(v.mode,"dhcp"))return "wan_proto";
    if(strcmp(ip,v.ip))return "lease_address";
    if(!*v.server)return "lease_server";
    FILE *f=fopen(STATE_ROOT "/proc/uptime","r");
    if(!f)return "lease_clock";
    long now;
    int ok=fscanf(f,"%ld",&now)==1&&now>=0;
    fclose(f);
    if(!ok)return "lease_clock";
    if(v.expiry-v.duration>now||v.expiry<=now)return "lease_expiry";
    return NULL;
}
static int online(void){return wan_problem(NULL)==NULL;}
static int lease_action(int release){
    char mode[64],ip[16],mask[16];
    struct stat old,now;
    int was=!stat(DHCP_EXPIRY,&old);
    if(!config_get(1,mode)||strcmp(mode,"dhcp")||(release&&(!was||!online())))return 0;
    if(!dhcp_signal(WAN_CLIENT,release?SIGUSR2:SIGUSR1))return 0;
    for(unsigned i=0;i<150;i++){
        usleep(100000);
        if(release){
            if(stat(DHCP_EXPIRY,&now)&&errno==ENOENT&&interface_ip(ip,mask)&&!*ip&&offline_route())return 1;
        }else if(!stat(DHCP_EXPIRY,&now)&&(!was||now.st_ino!=old.st_ino||
             now.st_mtim.tv_sec!=old.st_mtim.tv_sec||now.st_mtim.tv_nsec!=old.st_mtim.tv_nsec)&&online())return 1;
    }
    fputs("DHCP transition unconfirmed\n",stderr);return 0;
}

#define WAN_PROFILE STATE_ROOT "/router/wan-profile"
#define WAN_PID STATE_ROOT "/tmp/rehost-udhcpc.pid"
static int no_client_file(void){
    struct stat s;
    return lstat(WAN_PID,&s)<0&&errno==ENOENT;
}
static int profile_command(const char *op){
    static const char *const steps[]={
        "forwarding","address_clear","client_busy","protocol","mac","mac_store",
        "static_config","static_dns","firewall","static_ip","static_route","static_stats","client_start"
    };
    int stop=!strcmp(op,"stop"),code;
    char ip[16],mask[16],mode[64];
    if(!regular_root_exec(WAN_PROFILE))return failed("command");
    if(stop){
        if(!no_client_file()){
            struct stat st;
            if(lstat(WAN_PID,&st)||!S_ISREG(st.st_mode)||st.st_uid!=SERVER_UID||
               st.st_nlink!=1||(st.st_mode&022)||!dhcp_signal(WAN_CLIENT,SIGTERM))
                return failed("client_stop");
            if(!no_client_file())return failed("client_pid");
        }
        if(!interface_ip(ip,mask))return failed("address_read");
        if(*ip)op="clear";
    }else{
        if(!no_client_file())return failed("client_busy");
        if(!config_get(1,mode))return failed("protocol");
        if(!strcmp(mode,"static")){
            char addr[64],netmask[64],gw[64];
            if(!config_get(20,addr)||!config_get(21,netmask)||!config_get(22,gw)||
               !wan_triplet(addr,netmask,gw))return failed("static_config");
        }else if(strcmp(mode,"dhcp"))return failed("protocol");
    }
    /* Cold boot can be slow under emulation. Stop waiting as soon as
       the helper exits. Keep the shorter deadline for live changes. */
    unsigned seconds=!strcmp(op,"boot")?60:15;
    if(!run_fixed_status(WAN_PROFILE,op,NULL,seconds,&code)){
        if(code>=10&&(unsigned)(code-10)<sizeof steps/sizeof steps[0])return failed(steps[code-10]);
        return failed("command");
    }
    if(stop){
        if(!interface_ip(ip,mask)||*ip||!offline_route())return failed("address_clear");
        return 1;
    }
    if(!config_get(1,mode))return failed("protocol");
    if(!strcmp(mode,"dhcp"))return dhcp_signal(WAN_CLIENT,0)||failed("client_start");
    return no_client_file()||failed("client_busy");
}

static int decode_profile(const unsigned char *p,struct profile *s){
    char (*v)[64]=s->v;
    static const unsigned char zero[12]={0};
    const unsigned char *mac=p+144;
    if(p[0]>1||p[13]>1||!padded(p+22,61)||!padded(p+83,61))return 0;
    strcpy(v[HOST],(const char*)p+22);strcpy(v[DOMAIN],(const char*)p+83);
    if((*v[HOST]&&!label_ok(v[HOST],60,0))||(*v[DOMAIN]&&!label_ok(v[DOMAIN],60,1)))return 0;
    strcpy(v[PROTO],p[0]?"static":"dhcp");
    if(p[0]){
        if(!p[13]||!inet_ntop(AF_INET,p+1,v[ADDR],64)||!inet_ntop(AF_INET,p+5,v[MASK],64)||
           !inet_ntop(AF_INET,p+9,v[GATEWAY],64)||!wan_triplet(v[ADDR],v[MASK],v[GATEWAY]))return 0;
    }else if(memcmp(p+1,zero,12))return 0;
    strcpy(v[MANUAL],p[13]?"1":"0");
    if(p[13]){
        char a[16],b[16];
        if(!inet_ntop(AF_INET,p+14,a,16)||!dns_ip(a)||!inet_ntop(AF_INET,p+18,b,16)||
           !strcmp(a,b)||(!dns_ip(b)&&strcmp(b,"0.0.0.0")))return 0;
        if(!strcmp(b,"0.0.0.0"))strcpy(v[DNSLIST],a);
        else snprintf(v[DNSLIST],64,"%s %s",a,b);
        memcpy(v[LAN_DNS],v[DNSLIST],64);
    }else{
        if(memcmp(p+14,zero,8))return 0;
        strcpy(v[LAN_DNS],lan_now.address);
        *v[DNSLIST]=0;
    }
    strcpy(v[CLONE],memcmp(mac,zero,6)?"2":"0");
    if((mac[0]&1)||(!memcmp(mac,"\x52\x54\0\x12\x34",5)&&
       (mac[5]>=0x56&&mac[5]<=0x5a&&mac[5]!=0x57)))return 0;
    snprintf(v[MAC],64,"%02x:%02x:%02x:%02x:%02x:%02x",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
    return 1;
}
static int write_profile(const struct profile *s){
    unsigned limit=!strcmp(s->v[PROTO],"static")?COUNT_KEYS:ADDR;
    int ok=1;
    for(unsigned i=0;i<limit;i++)if(!set_key(index_key[i],key_name[i],s->v[i])){
        if(ok)failed_at=key_name[i];
        ok=0;
    }
    return ok;
}
static int check_profile(const struct profile *s,const struct lan_pool *pool){
    const struct profile *fixed=!strcmp(s->v[PROTO],"static")?s:NULL;
    const char *issue=NULL;
    for(unsigned i=0;i<150;i++){
        issue=wan_problem(fixed);
        if(!issue)break;
        usleep(100000);
    }
    if(issue)return failed(issue);
    char got[64],list[2][16];
    FILE *f=fopen(STATE_ROOT "/sys/class/net/eth1/address","r");
    if(!f)return failed("mac_read");
    int match=fscanf(f,"%63s",got)==1&&!strcmp(got,!strcmp(s->v[CLONE],"2")?s->v[MAC]:"52:54:00:12:34:57");
    fclose(f);
    struct dns_values d={0};
    strcpy(d.manual,s->v[MANUAL]);strcpy(d.configured,s->v[DNSLIST]);
    if(!match)return failed("mac_read");
    if(!config_get(11,d.learned)||!dns_list(&d,list))return failed("dns_read");
    if(pool->enabled&&!lan_stop())return failed("lan_stop");
    if(pool->enabled&&!run_fixed(LAN_SERVICE,"start",NULL,15))return failed("lan_start");
    if(pool->enabled&&*s->v[DOMAIN]){
        char buf[STORE_LIMIT+1],expect[88];size_t n;
        snprintf(expect,sizeof expect,"\noption domain %s\n",s->v[DOMAIN]);
        if(saved_read(LAN_CONF,buf,STORE_LIMIT,&n,0)!=1)return failed("lan_config");
        buf[n]=0;if(!strstr(buf,expect))return failed("lan_domain");
    }
    if(!pool_runtime_matches(pool))return failed("lan_readback");
    return dns_active(pool,list)||failed("dns_readback");
}
/* Neither a successful DHCP hook nor a successful config write proves
 * that the final client, forwarding state and lease are still usable.
 * Recheck after LAN reconfiguration and after the disk commit, while
 * the action lock is held. Do not retry the write or send another signal. */
static int confirm_profile(const struct profile *s){
    int fixed=!strcmp(s->v[PROTO],"static");
    const char *issue=NULL;
    for(unsigned i=0;i<8;i++){
        if(i)usleep(100000);
        if(fixed){
            char proto[64];
            if(!no_client_file())return failed("client_busy");
            if(!config_get(1,proto)||strcmp(proto,"static")){issue="wan_proto";continue;}
        }else if(!dhcp_signal(WAN_CLIENT,0)){issue="client_missing";continue;}
        issue=wan_problem(fixed?s:NULL);
        if(!issue)return 1;
    }
    return failed(issue);
}
static int apply_profile(const struct profile *s,const struct lan_pool *pool){
    if(!write_profile(s)||!profile_command("start")||!check_profile(s,pool)||!confirm_profile(s))return 0;
    if(!nvram_commit_verified())return failed("commit");
    return confirm_profile(s);
}
static int wan_settings(const unsigned char *p){
    struct profile old={0},next={0};struct lan_pool pool;
    if(!decode_profile(p,&next))return failed("invalid_profile");
    if(!sr_compatible(&lan_now,&next))return failed("route_conflict");
    if(!disk_ok())return failed("state_disk");
    if(!network_ready())return failed("callbacks");
    if(!lan_pool_get(&pool))return failed("lan_pool");
    if(!pool_runtime_matches(&pool))return failed("lan_service");
    if(!read_profile(&old))return failed("read_profile");
    if(!regular_root_exec(WAN_PROFILE))return failed("command");
    int dynamic=!strcmp(old.v[PROTO],"dhcp");
    int bound=dynamic&&nv_expiry()>0;
    char previous_ip[16],previous_mask[16];
    int offline=dynamic&&!bound&&interface_ip(previous_ip,previous_mask)&&!*previous_ip&&offline_route();
    if(dynamic&&!dhcp_signal(WAN_CLIENT,0))return failed("client_identity");
    if(!dynamic&&!no_client_file())return failed("client_busy");
    if(bound&&!lease_action(1)){
        restoration=online()?"unchanged":"unconfirmed";
        return failed("dhcp_release");
    }
    if(!profile_command("stop")){
        /* Never use a second client to recover from an unconfirmed exit.
         * Resume the same client if it is still in RELEASED. */
        if(!no_client_file()||!strcmp(failed_at,"client_stop")){
            restoration=bound&&lease_action(0)?"restored":"unconfirmed";
            return 0;
        }
        /* The client exited but a later cleanup step failed. Retry cleanup
         * and restore the old profile using the normal recovery path. */
    }else if(apply_profile(&next,&pool))return 1;
    const char *original=failed_at;
    fprintf(stderr,"Internet Apply failed at %s, restoring previous configuration\n",original);
    restoration="incomplete";
    if(profile_command("stop")&&apply_profile(&old,&pool)){
        /* Preserve an explicit Release across a failed Apply. A fresh
         * DHCP process must first bind for the original client to release. */
        if(!offline||lease_action(1))restoration="restored";
        else fputs("Internet rollback could not restore released lease state\n",stderr);
    }
    else fprintf(stderr,"Internet rollback incomplete at %s\n",failed_at);
    failed_at=original;
    return 0;
}
