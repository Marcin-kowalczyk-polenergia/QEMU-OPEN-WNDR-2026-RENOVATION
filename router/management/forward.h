/* SPDX-License-Identifier: MIT
 * Dedicated settings record, shared by serial and HTTP. Lock order is
 * action then forwarding. udhcpc callbacks take only the second lock.
 */
#include "forward-row.h"
#include <sys/file.h>
#define PF_DISK DISK "/.wndr-port-forwards-v1"
#define PF_DIR STATE_ROOT "/router"
#define PF_RUN PF_DIR "/forwards.runtime"
struct pf_table {unsigned n;struct pf_row rows[PF_LIMIT];};
#include "forward-kernel.h"
static int pf_unique(const struct pf_table *t){
    unsigned count=0;
    if(t->n>PF_LIMIT)return 0;
    for(unsigned i=0;i<t->n;i++){
        const struct pf_row *a=&t->rows[i];
        if(!pf_valid(a))return 0;
        count+=(1+pf_num(a->ext+2)-pf_num(a->ext))*(a->proto==3?2:1);
        for(unsigned j=0;j<i;j++){
            const struct pf_row *b=&t->rows[j];
            if(!strcasecmp(a->name,b->name)||((a->proto&b->proto)&&
                pf_num(a->ext)<=pf_num(b->ext+2)&&pf_num(b->ext)<=pf_num(a->ext+2)))return 0;
        }
    }
    return count<=PF_SLOTS;
}
static int pf_read(struct pf_table *t){
    unsigned char b[12+PF_LIMIT*sizeof(struct pf_row)];size_t n=0;
    memset(t,0,sizeof *t);
    if(!disk_ok())return 0;
    int rc=saved_read(PF_DISK,b,sizeof b,&n,1);
    if(!rc)return 1;
    if(rc!=1||n<12||memcmp(b,"WPF1",4)||lan_word(b+4)>PF_LIMIT)return 0;
    t->n=lan_word(b+4);
    if(n!=12+sizeof(struct pf_row)*t->n||sr_checksum(b+12,n-12)!=lan_word(b+8))return 0;
    memcpy(t->rows,b+12,n-12);
    return pf_unique(t);
}
static int pf_save(const struct pf_table *t){
    unsigned char b[12+PF_LIMIT*sizeof(struct pf_row)]={'W','P','F','1'};
    if(!disk_ok()||!pf_unique(t))return 0;
    size_t n=t->n*sizeof(struct pf_row);
    lan_put(b+4,t->n);
    memcpy(b+12,t->rows,n);
    lan_put(b+8,sr_checksum(b+12,n));
    return saved_write(DISK,PF_DISK,b,n+12);
}
static int pf_fits(const struct pf_table *t,const struct lan_plan *p){
    for(unsigned i=0;i<t->n;i++)if(!lan_client(p,lan_word(t->rows[i].ip)))return 0;
    return 1;
}
static int pf_compatible(const struct lan_plan *p){
    struct pf_table t;
    return pf_read(&t)&&pf_fits(&t,p);
}
static int pf_lock(void){
    int fd=open(PF_DIR "/forwards.lock",O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
    if(fd<0)return -1;
    if(flock(fd,LOCK_EX)){close(fd);return -1;}
    return fd;
}
static void pf_stop(void){
    unlink(STATE_ROOT "/tmp/rehost-routing.ready");
    FILE *f=fopen(STATE_ROOT "/proc/sys/net/ipv4/ip_forward","w");
    if(f){fputs("0\n",f);fclose(f);}
    restoration="incomplete";
}
static uint32_t pf_iface_ip(void){
    char addr[16],mask[16];
    struct in_addr a;
    return interface_ip(addr,mask)&&inet_pton(AF_INET,addr,&a)==1?a.s_addr:0;
}
static int pf_socket(void){return socket(AF_INET,SOCK_RAW|SOCK_CLOEXEC,IPPROTO_RAW);}
static int pf_boot(void){
    struct pf_seed seed={0};
    struct pf_image a;
    if(!forwarding(0)||!pf_compatible(&lan_now)||access(PF_RUN,F_OK)==0||errno!=ENOENT)return 0;
    int fd=pf_socket();
    if(fd<0)return 0;
    for(int k=0;k<2;k++){
        if(!pf_get(fd,k,&a)||a.info.num_entries!=(k?6u:11u)||a.info.size>PF_BASE){
            close(fd);return 0;
        }
        seed.b[k].info=a.info;memcpy(seed.b[k].data,a.data,a.info.size);
    }
    close(fd);
    return saved_write(PF_DIR,PF_RUN,&seed,sizeof seed);
}
static int pf_current(struct pf_seed *s){
    size_t n;
    return saved_read(PF_RUN,s,sizeof *s,&n,1)==1&&n==sizeof *s;
}
struct pf_tx {
    struct pf_image old[2],next[2],base,seen;
    int fd;
};
static int pf_check(struct pf_tx *t,int k,const struct pf_image *exp){
    return pf_get(t->fd,k,&t->seen)&&pf_equal(&t->seen,exp);
}
static int pf_start(struct pf_tx *x,const struct pf_seed *s,const struct pf_table *a){
    for(int k=0;k<2;k++){
        if(!pf_image_make(x->old+k,s->b+k,k,s->wan,a)||!pf_check(x,k,x->old+k))return 0;
    }
    return 1;
}
static int pf_swap(struct pf_tx *x,int k,const struct pf_image *from,const struct pf_image *to){
    if(!pf_check(x,k,from))return 0;
    if(pf_equal(from,to))return 1;
    return pf_set(x->fd,from,to)&&pf_check(x,k,to);
}
static int pf_recover(struct pf_tx *x){
    /* Unknown rows belong to somebody else. Never erase them. */
    if(!pf_get(x->fd,0,&x->seen))return 0;
    const struct pf_image *from=pf_equal(&x->seen,x->old)?x->old:
        pf_equal(&x->seen,x->next)?x->next:&x->base;
    if(!pf_swap(x,0,from,&x->base))return 0;
    if(!pf_check(x,1,x->old+1)&&!pf_swap(x,1,x->next+1,x->old+1))return 0;
    return pf_swap(x,0,&x->base,x->old);
}
static int pf_update(struct pf_tx *x,struct pf_seed *s,const struct pf_table *a,
                     const struct pf_table *b,uint32_t wan,int persist){
    for(int k=0;k<2;k++)if(!pf_image_make(x->next+k,s->b+k,k,wan,b))return failed("policy_size");
    if(!pf_image_make(&x->base,s->b,0,0,a))return failed("policy_base");
    int diff=!pf_equal(x->old,x->next)||!pf_equal(x->old+1,x->next+1);
    int save=0,run=0;
    uint32_t prev=s->wan;
    const char *why="filter_close";
    if(diff){
        if(!pf_swap(x,0,x->old,&x->base))goto undo;
        why="nat_install";
        if(!pf_swap(x,1,x->old+1,x->next+1))goto undo;
        why="filter_install";
        if(!pf_swap(x,0,&x->base,x->next))goto undo;
    }
    why="policy_verify";
    if(!pf_check(x,0,x->next)||!pf_check(x,1,x->next+1))goto undo;
    if(prev!=wan){
        why="policy_runtime";run=1;s->wan=wan;
        if(!saved_write(PF_DIR,PF_RUN,s,sizeof *s))goto undo;
    }
    if(persist){
        why="forward_store";save=1;
        if(!pf_save(b))goto undo;
    }
    return 1;
undo:
    s->wan=prev;
    int ok=!diff||pf_recover(x);
    if(run){
        struct pf_seed now;
        if((!pf_current(&now)||memcmp(&now,s,sizeof *s))&&!saved_write(PF_DIR,PF_RUN,s,sizeof *s))ok=0;
    }
    if(save){
        struct pf_table now;
        if((!pf_read(&now)||now.n!=a->n||memcmp(now.rows,a->rows,a->n*sizeof *a->rows))&&!pf_save(a))ok=0;
    }
    if(!ok||!strcmp(why,"policy_verify"))pf_stop();
    else restoration="restored";
    return failed(why);
}
static int pf_edit(struct pf_table *t,const struct pf_request *q){
    unsigned i=0;
    if(!pf_fields(q))return failed("forward_fields");
    if(q->op==1){
        if(t->n==PF_LIMIT)return failed("forward_full");
        i=t->n++;
    }else{
        while(i<t->n&&memcmp(t->rows+i,&q->before,sizeof q->before))i++;
        if(i==t->n)return failed("forward_stale");
    }
    if(q->op==3){
        t->n--;
        if(i<t->n)memmove(t->rows+i,t->rows+i+1,(t->n-i)*sizeof q->before);
    }else t->rows[i]=q->after;
    if(!pf_fits(t,&lan_now))return failed("forward_lan");
    return pf_unique(t)||failed("forward_conflict");
}
/* An ordinary status read checks BOTH live tables. A disabled entry or a
 * valid setting without a current WAN binding is never labelled installed. */
static int pf_report(FILE *out,int json,const struct pf_table *a,uint32_t wan){
    char w[16]="";
    if(wan&&!inet_ntop(AF_INET,&wan,w,sizeof w))return 0;
    int live=wan&&forwarding(1)&&wan==pf_iface_ip();
    if(json)fprintf(out,"{\"schema\":1,\"gateway\":\"%s\",\"mask\":\"%s\",\"wan\":\"%s\","
        "\"online\":%s,\"limit\":%u,\"slots\":%u,\"forwards\":[",
        lan_now.address,lan_now.netmask,w,live?"true":"false",PF_LIMIT,PF_SLOTS);
    else fprintf(out,"%u of %u services   WAN %s\n",a->n,PF_LIMIT,live?w:"offline");
    for(unsigned i=0;i<a->n;i++){
        const struct pf_row *r=&a->rows[i];
        char ip[16],e[12],l[12];
        lan_text(lan_word(r->ip),ip);pf_span(r->ext,e);pf_span(r->local,l);
        if(json)fprintf(out,"%s{\"name\":\"%s\",\"protocol\":\"%s\",\"external\":\"%s\","
             "\"address\":\"%s\",\"internal\":\"%s\",\"active\":%s}",
             i?",":"",r->name,pf_protocol(r->proto),e,ip,l,r->active?"true":"false");
        else fprintf(out,"%s  %s  %s -> %s:%s  %s\n",r->name,pf_protocol(r->proto),e,ip,l,
             !r->active?"disabled":live?"installed":"waiting for WAN");
    }
    if(json)fputs("]}",out);
    return !ferror(out);
}
enum pf_op { PF_UPLINK, PF_DOWNLINK, PF_EDIT, PF_PRINT, PF_JSON };
static int pf_do(enum pf_op op,const unsigned char *data,FILE *out){
    int lock=pf_lock();
    if(lock<0)return failed("forward_busy");
    struct pf_table a,b;
    struct pf_seed s;
    struct pf_tx *x=calloc(1,sizeof *x);
    int ok=0,fd=-1;
    if(!x||(fd=pf_socket())<0||!pf_current(&s)||!pf_read(&a)||!pf_fits(&a,&lan_now)){
        failed("forward_read");goto done;
    }
    x->fd=fd;
    if(!pf_start(x,&s,&a)){failed("policy_drift");goto done;}
    if(op==PF_PRINT||op==PF_JSON){ok=pf_report(out,op==PF_JSON,&a,s.wan);goto done;}
    b=a;
    uint32_t next=0;
    if(op==PF_EDIT){
        struct pf_request q;
        memcpy(&q,data,sizeof q);
        if(!pf_edit(&b,&q))goto done;
        next=s.wan;
        if(next&&next!=pf_iface_ip()){failed("wan_changed");goto done;}
    }else if(op==PF_UPLINK){
        next=pf_iface_ip();
        if(!next||!forwarding(0)||access(STATE_ROOT "/tmp/rehost-routing.ready",F_OK)){
            failed("wan_unready");goto done;
        }
    }
    ok=pf_update(x,&s,&a,&b,next,op==PF_EDIT);
done:
    if(fd>=0)close(fd);
    free(x);close(lock);return ok;
}
