/* SPDX-License-Identifier: MIT
 * Called only by the authenticated H operation under the action lock.
 * Change the saved network as one group, leave live services alone until
 * normal clean reboot. Refuse to orphan or silently erase a reservation.
 */
static int lan_compatible(const struct lan_plan *p){
    struct profile w;
    if(lan_overlap(p,ISP_GATEWAY,ISP_MASK)||!read_profile(&w))return 0;
    if(!strcmp(w.v[PROTO],"static")&&lan_overlap(p,w.v[ADDR],w.v[MASK]))return 0;
    return 1;
}
static int lan_boot(void){
    char a[64],m[64];
    struct lan_pool pool;
    return config_get(5,a)&&config_get(6,m)&&lan_parse(&lan_now,a,m)&&
        lan_compatible(&lan_now)&&lan_pool_get(&pool);
}
static int lan_save(const struct lan_plan *p,const struct lan_pool *pool,
                    const struct reservations *res,const char *const names[3],const char *dns){
    static const char *keys[]={"friendly_name","wps_device_name","wsc_friendlyname"};
    lan_now=*p;
    int ok=set_key(5,"lan_ipaddr",p->address);
    ok&=set_key(6,"lan_netmask",p->netmask);
    for(unsigned i=0;i<3;i++)ok&=set_key(14+i,keys[i],names[i]);
    if(dns)ok&=set_key(13,"dhcp_dns",dns);
    ok&=pool_write(pool);
    if(res->n)ok&=rs_write_nv(res);
    return ok;
}
static int change_lan(const unsigned char *p,int *restarting){
    struct lan_plan next,previous=lan_now;
    struct lan_pool pool={p[0],lan_word(p+24),lan_word(p+28)},old;
    struct reservations res={0};
    char ip[16],m[16],saved[3][64],dns[64];
    const char *name=(const char*)p+3;
    if(!inet_ntop(AF_INET,p+16,ip,16)||!inet_ntop(AF_INET,p+20,m,16)||
       !lan_parse(&next,ip,m)||p[1]||p[2]||!lan_span(&next,pool.first,pool.last))return failed("lan_address");
    if(next.ip==previous.ip&&next.mask==previous.mask)return lan_settings(p);
    if(!lan_compatible(&next))return failed("wan_overlap");
    if(!pf_compatible(&next))return failed("forward_conflict");
    struct profile sr_profile;
    if(!read_profile(&sr_profile)||!sr_compatible(&next,&sr_profile))return failed("route_conflict");
    if(!disk_ok()||!reboot_environment()||!padded(p+3,13)||!label_ok(name,12,0)||
       pool.enabled>1||!lan_pool_get(&old)||!config_get(13,dns)||!rs_load(&res))return failed("lan_preflight");
    struct reservations moved=res;
    for(unsigned i=0;i<res.n;i++)
        if(!lan_move(&previous,&next,moved.row[i]))return failed("reservation_conflict");
    if(!rs_unique_for(&moved,&next))return failed("reservation_conflict");
    const char *before[3]={saved[0],saved[1],saved[2]},*after[3]={name,name,name};
    for(unsigned i=0;i<3;i++)if(!config_get(14+i,saved[i]))return failed("lan_readback");
    int change_dns=!strcmp(dns,previous.address);
    if(lan_save(&next,&pool,&moved,after,change_dns?next.address:NULL)&&
       nvram_commit_verified()&&request_reboot()){
        *restarting=1;
        return 1;
    }
    restoration=lan_save(&previous,&old,&res,before,change_dns?dns:NULL)&&
        nvram_commit_verified()?"restored":"incomplete";
    return failed("lan_commit");
}
