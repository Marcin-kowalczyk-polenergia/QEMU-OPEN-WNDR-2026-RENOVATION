/* SPDX-License-Identifier: MIT
 * Portable settings for the wired WNDR4500v2 guest. The format is a list of
 * typed values. There is deliberately no field for arbitrary keys or paths.
 * All wire members are octets. SHA-256 detects damage, not authorship.
 */
#include <nettle/sha2.h>
#include <stddef.h>
static int hardware(const char *,unsigned char *,int);
struct bk_file {
    unsigned char tag[16], lan[32], wan[150], filter, nr, ns, nf;
    unsigned char res[RS_MAX][RS_LEN];
    struct sr_row routes[SR_LIMIT];
    struct pf_row forwards[PF_LIMIT];
    unsigned char sha[32];
};
_Static_assert(sizeof(struct bk_file)==BK_SIZE && offsetof(struct bk_file,sha)==BK_SIZE-32,"wired config v1");
struct bk_plan {
    struct lan_plan lan;
    struct lan_pool pool;
    struct profile wan;
    struct reservations res;
    struct sr_table routes;
    struct pf_table forwards;
};
static void bk_hash(const void *p,size_t n,unsigned char out[32]){
    struct sha256_ctx h;
    sha256_init(&h);sha256_update(&h,n,p);sha256_digest(&h,32,out);
}
static int bk_rows(void *dst,const void *src,size_t width,unsigned count,unsigned limit){
    const unsigned char *p=src;
    if(count>limit)return 0;
    for(size_t i=width*count;i<width*limit;i++)if(p[i])return 0;
    memcpy(dst,p,width*count);
    return 1;
}
static int bk_decode(const struct bk_file *f,struct bk_plan *p){
    static const char tag[16]=BK_TAG;
    unsigned char got[32];
    const unsigned char *l=f->lan;
    char ip[16],mask[16];
    memset(p,0,sizeof *p);
    bk_hash(f,offsetof(struct bk_file,sha),got);
    if(memcmp(f->tag,tag,16)||memcmp(f->sha,got,32)||(f->filter&~0xbf)||
       l[0]>1||l[1]||l[2]||!padded(l+3,13)||!label_ok((const char*)l+3,12,0)||
       !lan_parse(&p->lan,lan_text(lan_word(l+16),ip),lan_text(lan_word(l+20),mask))||
       lan_overlap(&p->lan,ISP_GATEWAY,ISP_MASK))return 0;
    p->pool=(struct lan_pool){l[0],lan_word(l+24),lan_word(l+28)};
    if(!lan_span(&p->lan,p->pool.first,p->pool.last))return 0;
    /* WAN validation needs the prospective LAN, not the current bridge. */
    struct lan_plan saved=lan_now;
    lan_now=p->lan;
    int valid=decode_profile(f->wan,&p->wan);
    lan_now=saved;
    if(!valid)return 0;
    p->res.n=f->nr;p->routes.n=f->ns;p->forwards.n=f->nf;
    if(!bk_rows(p->res.row,f->res,RS_LEN,f->nr,RS_MAX)||
       !bk_rows(p->routes.rows,f->routes,sizeof *f->routes,f->ns,SR_LIMIT)||
       !bk_rows(p->forwards.rows,f->forwards,sizeof *f->forwards,f->nf,PF_LIMIT)||
       !rs_unique_for(&p->res,&p->lan)||!sr_unique(&p->routes)||
       !pf_unique(&p->forwards)||!pf_fits(&p->forwards,&p->lan))return 0;
    for(unsigned i=0;i<f->ns;i++)
        if(f->routes[i].active&&!sr_fits(&f->routes[i],&p->lan,&p->wan))return 0;
    return 1;
}
static int bk_export(struct bk_file *f){
    struct bk_plan p={0};
    char name[64],(*v)[64]=p.wan.v;
    uint32_t mask;
    if(!lan_pool_read(&p.pool,name)||!label_ok(name,12,0)||
       !read_profile(&p.wan)||!current_filter(&mask)||!rs_load(&p.res)||
       !sr_read(&p.routes)||!pf_read(&p.forwards))return 0;
    memset(f,0,sizeof *f);
    memcpy(f->tag,BK_TAG,sizeof BK_TAG);
    unsigned char *l=f->lan,*w=f->wan;
    l[0]=p.pool.enabled;memcpy(l+3,name,strlen(name));
    lan_put(l+16,lan_now.ip);lan_put(l+20,lan_now.mask);
    lan_put(l+24,p.pool.first);lan_put(l+28,p.pool.last);
    if(!strcmp(v[PROTO],"static")){
        w[0]=1;
        if(inet_pton(AF_INET,v[ADDR],w+1)!=1||inet_pton(AF_INET,v[MASK],w+5)!=1||
           inet_pton(AF_INET,v[GATEWAY],w+9)!=1)return 0;
    }
    if(!strcmp(v[MANUAL],"1")){
        struct dns_values d={0};char list[2][16];
        strcpy(d.manual,"1");strcpy(d.configured,v[DNSLIST]);w[13]=1;
        if(!dns_list(&d,list)||inet_pton(AF_INET,list[0],w+14)!=1||
           (*list[1]&&inet_pton(AF_INET,list[1],w+18)!=1))return 0;
    }else if(strcmp(v[MANUAL],"0"))return 0;
    if(strlen(v[HOST])>60||strlen(v[DOMAIN])>60)return 0;
    memcpy(w+22,v[HOST],strlen(v[HOST]));memcpy(w+83,v[DOMAIN],strlen(v[DOMAIN]));
    if(!strcmp(v[CLONE],"2")){
        if(!hardware(v[MAC],w+144,0))return 0;
    }else if(strcmp(v[CLONE],"0"))return 0;
    f->filter=mask&0xbf;
    f->nr=p.res.n;f->ns=p.routes.n;f->nf=p.forwards.n;
    memcpy(f->res,p.res.row,RS_LEN*f->nr);
    memcpy(f->routes,p.routes.rows,sizeof *f->routes*f->ns);
    memcpy(f->forwards,p.forwards.rows,sizeof *f->forwards*f->nf);
    bk_hash(f,offsetof(struct bk_file,sha),f->sha);
    return bk_decode(f,&p);
}

#include "backup-disk.h"
static int bk_write(const struct bk_file *f,const struct bk_plan *p){
    const char *name=(const char*)f->lan+3;
    const char *names[]={name,name,name};
    char text[32];uint32_t prev;
    if(!current_filter(&prev))return 0;
    snprintf(text,sizeof text,"%lu",(unsigned long)((prev&~0xbfu)|f->filter));
    return lan_save(&p->lan,&p->pool,&p->res,names,NULL)&&
        (p->res.n||rs_write_nv(&p->res))&&write_profile(&p->wan)&&
        set_key(0,"log_filter",text)&&sr_save(&p->routes)&&pf_save(&p->forwards)&&
        nvram_commit_verified();
}
static int bk_read(const char *path,struct bk_file *f,struct bk_plan *p){
    size_t n;
    return saved_read(path,f,sizeof *f,&n,1)==1&&n==sizeof *f&&bk_decode(f,p);
}
static int bk_reject(void){
    if(bk_present(BK_GUARD))return bk_rollback();
    if(!bk_drop(BK_PENDING)||!bk_sync())return 0;
    bk_note('R');return 1;
}
/* PID 1 calls these in order, before br0 and all service consumers.
 * Each new RAM database is seeded by the same boot-time nvram get. */
static int bk_boot(const char *cmd){
    if(!disk_ok()||getppid()!=1)return 0;
    if(!strcmp(cmd,"restore-recover")){
        if(bk_present(BK_GUARD))return bk_rollback();
        for(int i=0;i<3;i++)if(bk_present(bk_undo[i]))return bk_clean();
        return 1;
    }
    struct bk_plan p;
    struct bk_file f,out;
    if(!strcmp(cmd,"restore-apply")){
        if(!bk_present(BK_PENDING))return 1;
        if(!bk_read(BK_PENDING,&f,&p)||!bk_begin()||!bk_write(&f,&p)||!bk_drop(NVRAM_DB))
            return bk_reject();
        return 1;
    }
    if(!strcmp(cmd,"restore-verify")){
        if(!bk_present(BK_GUARD))return 1;
        if(!bk_read(BK_PENDING,&f,&p)||!lan_boot()||!bk_export(&out)||memcmp(&out,&f,sizeof f))
            return bk_rollback();
        if(!bk_close_journal())return 0;
        bk_note('Y');return 1;
    }
    return 0;
}
static int bk_queue(const struct bk_file *f){
    if(!bk_idle()||!reboot_environment())return 0;
    if(saved_write(DISK,BK_PENDING,f,sizeof *f)&&request_reboot())return 1;
    if(!bk_drop(BK_PENDING)||!bk_sync())fprintf(stderr,"WNDR: inspect pending restore before reboot\n");
    return 0;
}
/* Preview is read-only. Compare both inputs under the common action
 * lock at confirmation so even a second administrator's edit invalidates it. */
static int bk_preview(const struct bk_file *f,struct bk_plan *p,unsigned char receipt[32]){
    struct bk_file before;unsigned char pair[64];
    if(!bk_decode(f,p)||!bk_export(&before))return 0;
    memcpy(pair,before.sha,32);memcpy(pair+32,f->sha,32);
    bk_hash(pair,sizeof pair,receipt);return 1;
}
static int bk_answer(const char *problem){
    headers(1);
    printf("{\"schema\":1,\"accepted\":false,\"step\":\"%s\"}\n",problem);
    return 0;
}
static int bk_web(char op,const unsigned char *d){
    struct bk_file f;struct bk_plan p;unsigned char receipt[32];
    if(op=='Z'){
        headers(1);printf("{\"schema\":1,\"status\":\"%s\"}\n",bk_status());return 0;
    }
    if(!bk_idle())return bk_answer("busy");
    if(op=='K'){
        if(!bk_export(&f))return unavailable();
        puts("Content-Type: application/octet-stream\nCache-Control: no-store\n");
        return fwrite(&f,1,sizeof f,stdout)==sizeof f?0:1;
    }
    memcpy(&f,d,sizeof f);
    if(!bk_preview(&f,&p,receipt))return bk_answer("invalid");
    if(op=='X'){
        if(memcmp(receipt,d+sizeof f,32))return bk_answer("changed");
        if(!bk_queue(&f))return bk_answer("queue");
        headers(1);puts("{\"schema\":1,\"accepted\":true,\"restarting\":true}");return 0;
    }
    headers(1);
    printf("{\"schema\":1,\"accepted\":true,\"name\":\"%s\",\"ip\":\"%s\",\"mask\":\"%s\","
           "\"dhcp\":%s,\"wan\":\"%s\",\"reservations\":%u,\"routes\":%u,\"forwards\":%u,\"receipt\":\"",
           f.lan+3,p.lan.address,p.lan.netmask,f.lan[0]?"true":"false",p.wan.v[PROTO],f.nr,f.ns,f.nf);
    for(size_t i=0;i<32;i++)printf("%02x",receipt[i]);
    puts("\"}");return 0;
}
