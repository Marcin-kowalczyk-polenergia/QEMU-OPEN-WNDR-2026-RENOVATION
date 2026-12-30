/* Original NVRAM keys are authoritative. Retain the old record read-only
 * for migration. Only the two lines consumed by udhcpd go in /tmp. */
#define RS_FILE DISK "/.wndr-lan-reservations-v1"
#define RS_RUNTIME STATE_ROOT "/tmp/udhcpd_resrv.conf"
#include "reservation-record.h"
static int rs_load(struct reservations *s){
    size_t n;
    if(!disk_ok())return 0;
    struct rs_lists lists;
    int seen=rs_fetch(&lists);
    if(seen<0)return 0;
    if(seen)return rs_decode(s,&lists);
    unsigned char legacy[RS_OLD*RS_MAX];
    int rc=saved_read(RS_FILE,legacy,sizeof legacy,&n,1);
    return rc>=0&&rs_legacy(s,legacy,n);
}
static void rs_encode(const struct reservations *s,struct rs_lists *out){
    /* Per entry including separator: IPv4 <=16, MAC <=18, name <=21.
     * Each string fits RS_WIDTH and udhcpd's 2 KiB line buffer. */
    memset(out,0,sizeof *out);
    char *ip=out->value[0],*mac=out->value[1],*names=out->value[2];
    for(unsigned i=0;i<s->n;i++){
        const unsigned char *r=s->row[i];
        ip+=sprintf(ip,"%s%u.%u.%u.%u",i?" ":"",r[0],r[1],r[2],r[3]);
        mac+=sprintf(mac,"%s%02X:%02X:%02X:%02X:%02X:%02X",i?" ":"",r[4],r[5],r[6],r[7],r[8],r[9]);
        names+=sprintf(names,"%s%.20s",i?"|":"",(const char*)r+10);
    }
}
static size_t rs_render(const struct reservations *s,char buf[STORE_LIMIT]){
    if(!s->n)return 0;
    struct rs_lists lists;
    rs_encode(s,&lists);
    return (size_t)sprintf(buf,"%s\n%s\n",lists.value[0],lists.value[1]);
}
static int rs_write_nv(const struct reservations *s){
    struct rs_lists want,actual;
    char arg[RS_WIDTH+32];
    rs_encode(s,&want);
    int ok=1;
    for(unsigned i=0;i<3;i++){
        snprintf(arg,sizeof arg,"%s=%s",rs_keys[i],want.value[i]);
        if(!run_fixed(NVRAM_CLI,"set",arg,3))ok=0;
    }
    return ok&&rs_fetch(&actual)==7&&!memcmp(&want,&actual,sizeof want);
}
static int rs_update(struct reservations *s,const unsigned char *data){
    unsigned op=data[0],i=0;
    const unsigned char *old=data+1,*next=old+RS_LEN;
    unsigned char empty[RS_LEN]={0};
    if(op<1||op>3)return 0;
    if(op==1){
        if(memcmp(old,empty,RS_LEN)||s->n==RS_MAX)return 0;
        i=s->n++;
    }else{
        while(i<s->n&&memcmp(old,s->row[i],RS_LEN))i++;
        if(i==s->n)return 0;
    }
    if(op==3){
        if(memcmp(next,empty,RS_LEN))return 0;
        s->n--;
        if(i<s->n)memmove(s->row[i],s->row[i+1],(s->n-i)*RS_LEN);
    }else memcpy(s->row[i],next,RS_LEN);
    return rs_unique(s);
}
static int rs_apply(const unsigned char *data){
    struct reservations saved={0},next;
    char before[STORE_LIMIT],buf[STORE_LIMIT];size_t n;
    if(!rs_load(&saved)||saved_read(RS_RUNTIME,before,sizeof before,&n,0)<0)return 0;
    size_t len=rs_render(&saved,buf);
    /* seed_lan restores the RAM file at boot. Only edit a matching copy. */
    if(!data||len!=n||memcmp(before,buf,n))return 0;
    next=saved;
    if(!rs_update(&next,data))return 0;
    struct lan_pool pool;
    if(!regular_root_exec(LAN_SERVICE)||!lan_pool_get(&pool)||!pool_runtime_matches(&pool))return 0;
    len=rs_render(&next,buf);
    if((!pool.enabled||lan_stop())&&
       rs_write_nv(&next)&&
       saved_write(STATE_ROOT "/tmp",RS_RUNTIME,buf,len)&&
       (!pool.enabled||run_fixed(LAN_SERVICE,"start",NULL,15))&&pool_runtime_matches(&pool)&&
       nvram_commit_verified())return 1;
    fputs("LAN reservation update failed, restoring previous configuration\n",stderr);
    int stopped=!pool.enabled||lan_stop();
    int reverted=rs_write_nv(&saved);
    int restored=stopped&&saved_write(STATE_ROOT "/tmp",RS_RUNTIME,before,n);
    int committed=reverted&&nvram_commit_verified();
    if(!restored||(pool.enabled&&!run_fixed(LAN_SERVICE,"start",NULL,15))||
       !pool_runtime_matches(&pool)||!committed)fputs("LAN reservation rollback incomplete\n",stderr);
    return 0;
}
