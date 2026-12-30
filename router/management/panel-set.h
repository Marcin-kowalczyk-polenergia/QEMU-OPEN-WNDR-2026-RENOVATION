/* SPDX-License-Identifier: MIT
 * Build the same typed forms the panel uses. Do not construct JSON strings
 * from user text or hand raw NVRAM assignments to the shell.
 */
static Form *allocated(Form *v){if(!v)_Exit(1);return v;}
static Form *object(void){return allocated(json_object_new_object());}
static void add_field(Form *j,const char *k,Form *v){
    if(json_object_object_add(j,k,v))_Exit(1);
}
static void add_text(Form *j,const char *k,const char *s){
    add_field(j,k,allocated(json_object_new_string(s)));
}
static void add_flag(Form *j,const char *k,int flag){
    add_field(j,k,allocated(json_object_new_boolean(flag)));
}
static int submit(char op,Form *f,int (*pack)(Form *,unsigned char *),size_t size){
    unsigned char data[192]={0};
    int valid=size<=sizeof data&&pack(f,data);
    json_object_put(f);
    if(!valid)return problem("invalid settings, check the form fields");
    return panel_apply(op,data,size);
}
static int row_change(char op,const char *verb,Form *before,Form *after){
    Form *f=object();
    add_text(f,"op",verb);add_field(f,"old",before);add_field(f,"new",after);
    if(op=='J')return submit(op,f,pf_form,sizeof(struct pf_request));
    return op=='T'?submit(op,f,sr_form,sizeof(struct sr_request)):submit(op,f,reserve,1+2*RS_LEN);
}
static Form *route_row(const char *name,const char *ip,const char *mask,const char *via,int metric,int active){
    Form *r=object();
    add_text(r,"name",name);add_text(r,"destination",ip);add_text(r,"mask",mask);
    add_text(r,"gateway",via);add_field(r,"metric",allocated(json_object_new_int(metric)));
    add_flag(r,"active",active);return r;
}
static Form *stored_route(const struct sr_row *r,int enabled){
    char ip[16],mask[16],via[16];
    return route_row(r->name,lan_text(lan_word(r->dest),ip),lan_text(lan_word(r->mask),mask),
        lan_text(lan_word(r->via),via),r->metric,enabled);
}
static int panel_route(int n,char **v){
    int add=!strcmp(v[0],"add"),edit=!strcmp(v[0],"edit"),del=!strcmp(v[0],"delete");
    int enable=toggle(v[0]);
    if(!((add&&n==6)||(edit&&n==7)||((del||enable>=0)&&n==2)))return syntax();
    Form *before=NULL,*after=NULL;
    if(!add){
        struct sr_table t;
        if(!sr_read(&t))return problem("routes unavailable");
        unsigned i=0;
        while(i<t.n&&strcmp(t.rows[i].name,v[1]))i++;
        if(i==t.n)return problem("route name not found");
        before=stored_route(t.rows+i,t.rows[i].active);
        if(enable>=0)after=stored_route(t.rows+i,enable);
    }
    if(add||edit){
        char **row=v+1+edit,ip[16],mask[16];
        int metric=decimal(row[3],15),active=toggle(row[4]);
        if(metric<1||active<0||!split_ip(row[1],ip,mask)){json_object_put(before);return syntax();}
        after=route_row(row[0],ip,mask,row[2],metric,active);
    }
    return row_change('T',enable>=0?"edit":v[0],before,after);
}
static Form *reservation_row(const char *ip,const char *mac,const char *name){
    Form *r=object();add_text(r,"ipv4",ip);add_text(r,"mac",mac);add_text(r,"name",name);
    return r;
}
static int panel_reserve(int n,char **v){
    int add=!strcmp(v[0],"add"),edit=!strcmp(v[0],"edit"),del=!strcmp(v[0],"delete");
    if(!((add&&n==4)||(edit&&n==5)||(del&&n==2)))return syntax();
    Form *before=NULL,*after=NULL;
    if(!add){
        struct reservations t;
        if(!rs_load(&t))return problem("reservations unavailable");
        unsigned char ip[4];
        if(inet_pton(AF_INET,v[1],ip)!=1)return syntax();
        unsigned i=0;
        while(i<t.n&&memcmp(t.row[i],ip,4))i++;
        if(i==t.n)return problem("reserved address not found");
        unsigned char *m=t.row[i]+4;
        char mac[18],name[21]={0};
        snprintf(mac,sizeof mac,"%02x:%02x:%02x:%02x:%02x:%02x",m[0],m[1],m[2],m[3],m[4],m[5]);
        memcpy(name,t.row[i]+10,20);
        before=reservation_row(v[1],mac,name);
    }
    if(!del)after=reservation_row(v[1+edit],v[2+edit],v[3+edit]);
    return row_change('V',v[0],before,after);
}
/* Reject duplicate, misspelled or unrecognized options, including on a
 * valid command. Start from the current profile while the lock is held. */
static int options(int n,char **v,const char *const *keys,const char **out){
    for(int i=0;i<n;i++){
        const char *eq=strchr(v[i],'=');
        if(!eq)return 0;
        unsigned k=0;
        while(keys[k]&&(strlen(keys[k])!=(size_t)(eq-v[i])||memcmp(v[i],keys[k],strlen(keys[k]))))k++;
        if(!keys[k]||out[k])return 0;
        out[k]=eq+1;
    }
    return 1;
}
static int panel_lan(int n,char **v){
    const char *keys[]={"name","ip","dhcp","first","last",NULL},*opt[5]={0};
    int confirm=!strcmp(v[n-1],"reboot");
    if(strcmp(v[0],"set")||n-confirm<2||!options(n-1-confirm,v+1,keys,opt))return syntax();
    char name[64],ip[16],mask[16],first[16],last[16];
    struct lan_pool pool;
    if(!lan_pool_read(&pool,name))return problem("LAN settings unavailable");
    if(opt[1]&&!split_ip(opt[1],ip,mask))return syntax();
    int move=opt[1]&&(strcmp(ip,lan_now.address)||strcmp(mask,lan_now.netmask));
    if(move&&!confirm)return problem("a LAN address change restarts the router, append reboot to confirm");
    if(move&&(!opt[3]||!opt[4])){
        struct lan_plan next;
        if(!lan_parse(&next,ip,mask))return problem("invalid LAN address or prefix");
        if((!opt[3]&&!lan_client(&next,pool.first))||(!opt[4]&&!lan_client(&next,pool.last)))
            return problem("specify first=IP and last=IP on the new LAN");
    }
    if(!move&&confirm)return syntax();
    int enabled=opt[2]?toggle(opt[2]):(int)pool.enabled;
    if(enabled<0)return syntax();
    Form *f=object();
    add_text(f,"name",opt[0]?opt[0]:name);
    add_text(f,"ip",opt[1]?ip:lan_now.address);add_text(f,"netmask",opt[1]?mask:lan_now.netmask);
    add_flag(f,"enabled",enabled);
    add_text(f,"first",opt[3]?opt[3]:lan_text(pool.first,first));
    add_text(f,"last",opt[4]?opt[4]:lan_text(pool.last,last));
    return submit('H',f,lan,32);
}
static int panel_wan(int n,char **v){
    if(n==1&&!strcmp(v[0],"release"))return panel_apply('W',NULL,0);
    if(n==1&&!strcmp(v[0],"renew"))return panel_apply('R',NULL,0);
    const char *keys[]={"dns","mac","host","domain",NULL},*opt[4]={0};
    int fixed=!strcmp(v[0],"static"),keep=!strcmp(v[0],"set");
    int skip=fixed?3:1;
    if((!fixed&&!keep&&strcmp(v[0],"dhcp"))||n<skip||(keep&&n<2)||
       !options(n-skip,v+skip,keys,opt))return syntax();
    struct profile old={0};
    if(!read_profile(&old))return problem("WAN settings unavailable");
    char ip[16],mask[16],servers[2][16]={{0}};
    if(fixed&&!split_ip(v[1],ip,mask))return syntax();
    int manual=fixed||(keep&&!strcmp(old.v[PROTO],"static"));
    if(opt[0]){
        if(strcmp(opt[0],"auto")){
            const char *csv=opt[0],*sep=strchr(csv,',');
            size_t len=sep?(size_t)(sep-csv):strlen(csv);
            if(!len||len>=16||(sep&&(!sep[1]||strlen(sep+1)>=16)))return syntax();
            memcpy(servers[0],csv,len);
            if(sep)strcpy(servers[1],sep+1);
        }
    }else if(!strcmp(old.v[MANUAL],"1")){
        struct dns_values d={0};
        strcpy(d.manual,"1");strcpy(d.configured,old.v[DNSLIST]);
        if(!dns_list(&d,servers))return problem("supply dns=IP or dns=IP,IP");
    }else if(strcmp(old.v[MANUAL],"0"))return problem("specify DNS selection");
    if(manual&&!*servers[0])return problem("static WAN needs dns=IP or dns=IP,IP");
    if(!opt[1]&&strcmp(old.v[CLONE],"0")&&strcmp(old.v[CLONE],"2"))return problem("specify mac=default or mac=MAC");
    if(opt[1]&&!*opt[1])return syntax();
    const char *mac=opt[1]?(!strcmp(opt[1],"default")?"":opt[1]):
        (!strcmp(old.v[CLONE],"2")?old.v[MAC]:"");
    Form *f=object(),*ns=allocated(json_object_new_array());
    for(unsigned i=0;i<2&&*servers[i];i++)
        if(json_object_array_add(ns,allocated(json_object_new_string(servers[i]))))_Exit(1);
    add_field(f,"servers",ns);add_text(f,"mode",manual?"static":"dhcp");
    add_text(f,"ip",manual?(fixed?ip:old.v[ADDR]):"");
    if(manual){
        add_text(f,"netmask",fixed?mask:old.v[MASK]);
        add_text(f,"gateway",fixed?v[2]:old.v[GATEWAY]);
    }
    add_text(f,"mac",mac);add_text(f,"hostname",opt[2]?opt[2]:old.v[HOST]);
    add_text(f,"domain",opt[3]?opt[3]:old.v[DOMAIN]);
    return submit('I',f,internet,150);
}
#include "forward-panel.h"
static int panel_write(const char *cmd,int n,char **v){
    if(!strcmp(cmd,"forward"))return panel_forward(n,v);
    if(!strcmp(cmd,"route"))return panel_route(n,v);
    if(!strcmp(cmd,"reserve"))return panel_reserve(n,v);
    if(!strcmp(cmd,"lan"))return panel_lan(n,v);
    if(!strcmp(cmd,"wan"))return panel_wan(n,v);
    if(!strcmp(cmd,"tor")&&n==1&&toggle(v[0])>=0)return panel_apply(toggle(v[0])?'E':'S',NULL,0);
    if(!strcmp(cmd,"reboot")&&n==1&&!strcmp(v[0],"yes"))return panel_apply('B',NULL,0);
    if(!strcmp(cmd,"log")&&n==2){
        if(!strcmp(v[0],"clear")&&!strcmp(v[1],"yes"))return panel_apply('C',NULL,0);
        if(!strcmp(v[0],"filter")){
            int bitmask=decimal(v[1],191);
            if(bitmask<0||(bitmask&64))return syntax();
            unsigned char mask=(unsigned char)bitmask;
            return panel_apply('F',&mask,1);
        }
    }
    return syntax();
}
