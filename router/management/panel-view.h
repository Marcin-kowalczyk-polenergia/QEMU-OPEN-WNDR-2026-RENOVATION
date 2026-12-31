/* SPDX-License-Identifier: MIT
 * Use the same one-shot readers as the dashboard. No HTTP, sockets to a
 * manager, temporary files or extra polling processes. */
static void read_exec(const char *mode){
    if(!strcmp(mode,"wan"))
        execl(STATE_ROOT "/router/bin/router-wan-probe","router-wan-probe","--status",(char *)NULL);
    else execl(STATE_ROOT "/router/bin/router-state","router-state",mode,(char *)NULL);
    perror("panel reader");_exit(1);
}
static int panel_json(const char *key){
    if(!strcmp(key,"config"))return emit_read('C',0);
    if(!strcmp(key,"dhcp"))return emit_read('D',0);
    if(!strcmp(key,"forwards"))return emit_read('J',0);
    if(!strcmp(key,"routes"))return emit_read('T',0);
    if(!strcmp(key,"logs"))return emit_read('L',0);
    if(!strcmp(key,"state"))read_exec("all");
    if(!strcmp(key,"ports")||!strcmp(key,"clients")||!strcmp(key,"services")||!strcmp(key,"wan"))read_exec(key);
    return syntax();
}
static Form *snapshot(const char *mode){
    int p[2],status;
    if(pipe2(p,O_CLOEXEC))return NULL;
    pid_t pid=fork();
    if(pid<0){close(p[0]);close(p[1]);return NULL;}
    if(!pid){
        close(p[0]);
        if(dup2(p[1],1)<0)_exit(126);
        close(p[1]);signal(SIGALRM,SIG_DFL);alarm(8);
        read_exec(mode);
    }
    close(p[1]);
    size_t n=0,cap=4096,max=2*1024*1024;
    unsigned char *data=malloc(cap);
    int ok=0;
    while(data){
        if(n==cap){
            if(cap>=max)break;
            unsigned char *d=realloc(data,cap*=2);
            if(!d)break;
            data=d;
        }
        ssize_t got=read(p[0],data+n,cap-n);
        if(got<0&&errno==EINTR)continue;
        if(got<=0){ok=!got;break;}
        n+=(size_t)got;
    }
    close(p[0]);
    pid_t done;do{done=waitpid(pid,&status,0);}while(done<0&&errno==EINTR);
    while(n&&isspace(data[n-1]))n--;
    Form *j=ok&&done==pid&&WIFEXITED(status)&&!WEXITSTATUS(status)?parse_limited(data,n,max):NULL;
    free(data);
    if(j&&json_object_get_int(field(j,"schema"))!=1){json_object_put(j);return NULL;}
    return j;
}
/* Names can originate in DHCP. Keep terminal controls off the UART. */
static const char *display(const char *s){
    if(!s||!*s)return "-";
    for(const unsigned char *c=(const unsigned char *)s;*c;c++)if(*c<32||*c>126)return "?";
    return s;
}
static const char *value(Form *v){return display(v?json_object_get_string(v):NULL);}
static const char *show(Form *r,const char *k){return value(r?field(r,k):NULL);}
static size_t items(Form *a){return json_object_is_type(a,json_type_array)?json_object_array_length(a):0;}
static Form *item(Form *a,size_t i){return i<items(a)?json_object_array_get_idx(a,i):NULL;}
static int panel_tor(void){
    unsigned procs,ports;
    int ok=tor_observe(&procs,&ports);
    struct tor_sample s;
    const char *state=tor_status(ok?NULL:"LAN, process or listener scan failed",procs,ports,&s);
    if(s.error)printf("Tor  %s",s.error);
    else printf("Tor services %s",state);
    if(s.progress>=0)printf("  %d%%  %s",s.progress,display(s.summary));
    if(s.reason[0])printf("  %s",s.reason);
    putchar('\n');
    return 0;
}
/* Ask Tor directly even if Privoxy or the bridge is still starting. */
static const char *panel_control(enum tor_info what,char *reply,size_t size){
    unsigned procs;
    if(!tor_processes(&procs))return "Process scan incomplete";
    if(proxy_conflict)return "Conflicting proxy processes";
    if(!(procs&PROC_TOR)||!tor_leader)return "Tor is not running";
    return tor_getinfo(what,reply,size);
}
static int panel_tor_detail(int watch){
    char reply[2048],last[2048]="";
    do{
        const char *error=panel_control(TOR_DETAIL,reply,sizeof reply);
        unsigned delay=10;
        if(error){
            if(!watch)return problem(error);
            if(strcmp(error,last))problem(error);
            snprintf(last,sizeof last,"%s",error);
        }else if(strcmp(reply+8,last)){
            delay=5;
            /* Omit the authentication acknowledgement. Keep Tor's field names,
             * values and result code. Never send terminal escapes to the UART. */
            for(char *p=reply+8;*p;p++){
                unsigned char c=*p;
                if(c=='\r'&&p[1]=='\n')continue;
                putchar(c=='\n'||(c>=32&&c<=126)?c:'?');
            }
            if(fflush(stdout))return 1;
            strcpy(last,reply+8);
        }
        if(watch)sleep(delay);
    }while(watch);
    return 0;
}
static int panel_clients(void){
    Form *j=snapshot("clients");
    if(!j)return problem("client table unavailable");
    Form *a=field(j,"clients"),*sources=field(j,"client_sources");
    if(!sources||field(sources,"leases_error")||field(sources,"arp_error")||field(sources,"fdb_error"))
        puts("Some device information is unavailable.");
    Form *reserved=field(j,"reservations");
    puts("MAC                IPv4             Name                  Evidence");
    for(size_t i=0;i<items(a);i++){
        Form *r=item(a,i),*leases=field(r,"leases"),*ips=field(r,"arp_ipv4");
        const char *mac=show(r,"mac"),*evidence=show(r,"evidence"),*fallback="-";
        if(!strcmp(evidence,"lease_only"))continue;
        for(size_t k=0;k<items(reserved);k++){
            Form *entry=item(reserved,k);
            if(!strcasecmp(show(entry,"mac"),mac)){fallback=show(entry,"name");break;}
        }
        size_t rows=items(ips)?items(ips):items(leases);
        for(size_t k=0;k<(rows?rows:1);k++){
            const char *ip=items(ips)?value(item(ips,k)):show(item(leases,k),"ipv4");
            const char *name=fallback;
            for(size_t n=0;n<items(leases);n++){
                Form *l=item(leases,n);
                const char *host=str(l,"hostname");
                if(host&&*host&&!strcmp(show(l,"ipv4"),ip)){name=display(host);break;}
            }
            printf("%-18s %-16s %-21.21s %s\n",mac,ip,name,evidence);
        }
    }
    json_object_put(j);return 0;
}
static Form *port_by_name(Form *j,const char *name){
    Form *a=j?field(j,"interfaces"):NULL;
    for(size_t i=0;i<items(a);i++){
        Form *r=item(a,i);
        if(!strcmp(show(r,"name"),name))return r;
    }
    return NULL;
}
static void rate(Form *now,Form *prev,const char *k,double seconds){
    const char *s=show(field(now,"counters"),k);
    const char *t=prev?show(field(prev,"counters"),k):"-";
    if(seconds>0&&isdigit((unsigned char)*s)&&isdigit((unsigned char)*t)&&
       !strcmp(show(now,"mac"),show(prev,"mac"))&&!strcmp(show(now,"carrier"),show(prev,"carrier"))){
        unsigned long long a=strtoull(s,NULL,10),b=strtoull(t,NULL,10);
        if(a>=b){printf(" %10.0f",(a-b)/seconds);return;}
    }
    printf(" %10s","-");
}
static int panel_stats(int interval){
    /* An async parent shell can leave SIGINT ignored or blocked across
     * exec. This loop is foreground-only and Ctrl-C must always end it. */
    if(interval){
        sigset_t intr;
        sigemptyset(&intr);sigaddset(&intr,SIGINT);
        if(signal(SIGINT,SIG_DFL)==SIG_ERR||sigprocmask(SIG_UNBLOCK,&intr,NULL))
            return problem("cannot enable the interrupt key");
    }
    Form *prev=NULL;
    for(;;){
        Form *j=snapshot("ports");
        if(!j){json_object_put(prev);return problem("port counters unavailable");}
        Form *a=field(j,"interfaces");
        double dt=prev?json_object_get_double(field(j,"uptime_seconds"))-
                       json_object_get_double(field(prev,"uptime_seconds")):0;
        printf("Up %s\n",show(j,"uptime_clock"));
        puts("Port  Link      Tx packets   Rx packets  Collisions     Tx B/s     Rx B/s");
        for(size_t i=0;i<items(a);i++){
            Form *r=item(a,i),*c=field(r,"counters"),*old=port_by_name(prev,show(r,"name"));
            printf("%-5s %-7s %12s %12s %11s",show(r,"label"),show(r,"operstate"),
                   show(c,"tx_packets"),show(c,"rx_packets"),show(c,"tx_collisions"));
            rate(r,old,"tx_bytes",dt);rate(r,old,"rx_bytes",dt);putchar('\n');
        }
        json_object_put(prev);
        if(!interval||fflush(stdout)){json_object_put(j);return !!ferror(stdout);}
        prev=j;sleep(interval);
    }
}
static void port_summary(const char *label,Form *port){
    printf("%s  %s  mask %s  MAC %s\n",label,show(port,"ipv4"),show(port,"netmask"),show(port,"mac"));
}
static int overview(int wan_only){
    /* The normal state reader needs br0 for reservation decoding.
     * Report what remains available if startup stopped before the LAN. */
    if(!lan_live()){
        char ip[16],mask[16],a[64],m[64];
        puts("No live IPv4 LAN profile on br0.");
        if(config_get(5,a)&&config_get(6,m))printf("Configured LAN %s  mask %s\n",display(a),display(m));
        if(interface_ip(ip,mask))printf("WAN %s  mask %s\n",display(ip),display(mask));
        printf("IPv4 forwarding %s\n",forwarding(1)?"on":forwarding(0)?"off":"unknown");
        if(!wan_only)return panel_tor();
        return problem("full WAN status unavailable until LAN startup");
    }
    Form *j=snapshot("ports");
    if(!j)return problem("port status unavailable");
    Form *w=field(j,"wan"),*dns=w?field(w,"dns"):NULL;
    if(!wan_only){
        const char *fwd=show(w,"ipv4_forwarding");
        printf("Up %s  IPv4 forwarding %s\n",show(j,"uptime_clock"),
               !strcmp(fwd,"1")?"on":!strcmp(fwd,"0")?"off":"unknown");
        port_summary("LAN",port_by_name(j,"br0"));
    }
    port_summary("WAN",port_by_name(j,"eth1"));
    printf("Gateway %s  DNS",show(w,"main_table_gateway"));
    if(!items(dns))printf(" -");
    for(size_t i=0;i<items(dns);i++)printf(" %s",value(item(dns,i)));
    Form *probe=snapshot("wan");
    printf("\nInternet %s",show(probe,"state"));
    if(probe&&field(probe,"reason"))printf(" (%s)",show(probe,"reason"));
    putchar('\n');
    json_object_put(probe);
    long uptime=json_object_get_int(field(j,"uptime_seconds"));
    json_object_put(j);
    if(!wan_only)return panel_tor();
    struct profile p={0};
    if(!read_profile(&p))return problem("WAN profile unavailable");
    printf("Mode %s  DNS setting %s  MAC setting %s\nHost %s  Domain %s\n",
        p.v[PROTO],!strcmp(p.v[MANUAL],"1")?display(p.v[DNSLIST]):"auto",
        !strcmp(p.v[CLONE],"2")?display(p.v[MAC]):"default",display(p.v[HOST]),display(p.v[DOMAIN]));
    if(!strcmp(p.v[PROTO],"static"))
        printf("Saved %s  mask %s  gateway %s\n",display(p.v[ADDR]),display(p.v[MASK]),display(p.v[GATEWAY]));
    else{
        struct wan_lease v;
        if(!read_wan_lease(&v)&&uptime>0&&v.expiry>uptime&&v.expiry-v.duration<=uptime)
            printf("DHCP server %s  obtained %ld s ago  expires in %ld s\n",
                   display(v.server),uptime-(v.expiry-v.duration),v.expiry-uptime);
        else puts("No confirmed current WAN lease.");
    }
    return 0;
}
static int panel_filter(void){
    uint32_t mask;
    if(!current_filter(&mask))return problem("log filter unavailable");
    printf("%u\n",(unsigned)(mask&191));return 0;
}
static int panel_show(const char *cmd){
    if(!strcmp(cmd,"log"))return journal_read(stdout);
    if(!strcmp(cmd,"status"))return overview(0);
    if(!strcmp(cmd,"wan"))return overview(1);
    if(!strcmp(cmd,"clients"))return panel_clients();
    if(!strcmp(cmd,"stats"))return panel_stats(0);
    if(!strcmp(cmd,"tor"))return panel_tor_detail(0);
    if(!strcmp(cmd,"lan")){
        struct lan_pool p;char name[64],first[16],last[16];
        if(!lan_pool_read(&p,name))return problem("LAN profile unavailable");
        printf("%s  %s  mask %s\nDHCP %s  %s - %s\n",display(name),lan_now.address,lan_now.netmask,
            p.enabled?"on":"off",lan_text(p.first,first),lan_text(p.last,last));
        return 0;
    }
    if(!strcmp(cmd,"forward"))return pf_do(PF_PRINT,NULL,stdout)?0:problem(failed_at);
    if(!strcmp(cmd,"route")){
        struct sr_table t;
        if(!sr_read(&t))return problem("routes unavailable");
        printf("%u of %u routes\n",(unsigned)t.n,SR_LIMIT);
        for(unsigned i=0;i<t.n;i++){
            struct sr_row *r=t.rows+i;
            char dest[16],via[16];int seen=sr_lookup(r);
            printf("%s  %s/%d via %s  metric %u  %s\n",r->name,
                lan_text(lan_word(r->dest),dest),__builtin_popcount(lan_word(r->mask)),
                lan_text(lan_word(r->via),via),r->metric,
                !r->active?"inactive":seen<0?"unknown":seen==2?"conflict":seen?"installed":"missing");
        }
        return 0;
    }
    if(!strcmp(cmd,"reserve")){
        struct reservations t;
        if(!rs_load(&t))return problem("reservations unavailable");
        printf("%u reservations\n",(unsigned)t.n);
        for(unsigned i=0;i<t.n;i++){
            char ip[16];unsigned char *m=t.row[i]+4;
            printf("%-15s %02x:%02x:%02x:%02x:%02x:%02x  %.20s\n",
                lan_text(lan_word(t.row[i]),ip),m[0],m[1],m[2],m[3],m[4],m[5],(char*)m+6);
        }
        return 0;
    }
    return syntax();
}
