/* SPDX-License-Identifier: MIT
 * Private guest settings, separate from vendor NVRAM.
 * The controller holds the common Apply lock throughout each mutation. */
#include "static-row.h"
#include <strings.h>
#define SR_FILE DISK "/.wndr-static-routes-v1"
struct sr_table { unsigned n; struct sr_row rows[SR_LIMIT]; };
static int sr_beside_wan(const struct sr_row *r,const char *ip,const char *mask){
    struct in_addr a,m;
    return inet_pton(AF_INET,ip,&a)==1 && inet_pton(AF_INET,mask,&m)==1 &&
        !sr_overlap(lan_word(r->dest),lan_word(r->mask),ntohl(a.s_addr),ntohl(m.s_addr));
}
static int sr_fits(const struct sr_row *r,const struct lan_plan *lan,const struct profile *wan){
    return sr_on_lan(r,lan)&&sr_beside_wan(r,ISP_GATEWAY,ISP_MASK)&&
        (strcmp(wan->v[PROTO],"static")||sr_beside_wan(r,wan->v[ADDR],wan->v[MASK]));
}
static int sr_unique(const struct sr_table *t){
    if(t->n>SR_LIMIT)return 0;
    for(unsigned i=0;i<t->n;i++){
        const struct sr_row *a=&t->rows[i];
        if(!sr_valid(a))return 0;
        for(unsigned j=0;j<i;j++){
            const struct sr_row *b=&t->rows[j];
            if(!strcasecmp(a->name,b->name)||(!memcmp(a->dest,b->dest,4)&&!memcmp(a->mask,b->mask,4)))return 0;
        }
    }
    return 1;
}
/* Version, count, corruption check, then only the complete fixed-size records. */
#define SR_SIZE (12+sizeof(struct sr_row)*SR_LIMIT)
static uint32_t sr_checksum(const unsigned char *p,size_t n){
    uint32_t h=2166136261u;
    for(size_t i=0;i<n;i++)h=(h^p[i])*16777619u;
    return h;
}
static int sr_read(struct sr_table *t){
    unsigned char b[SR_SIZE];size_t n=0;
    memset(t,0,sizeof *t);
    if(!disk_ok())return 0;
    int found=saved_read(SR_FILE,b,sizeof b,&n,1);
    if(!found)return 1;
    if(found!=1||n<12||memcmp(b,"WSR1",4)||lan_word(b+4)>SR_LIMIT)return 0;
    t->n=lan_word(b+4);
    if(n!=12+sizeof(struct sr_row)*t->n||lan_word(b+8)!=sr_checksum(b+12,n-12))return 0;
    memcpy(t->rows,b+12,n-12);
    return sr_unique(t);
}
static int sr_save(const struct sr_table *t){
    unsigned char b[SR_SIZE]={'W','S','R','1'};
    if(!disk_ok()||!sr_unique(t))return 0;
    size_t n=t->n*sizeof(struct sr_row);
    lan_put(b+4,t->n);
    memcpy(b+12,t->rows,n);
    lan_put(b+8,sr_checksum(b+12,n));
    return saved_write(DISK,SR_FILE,b,n+12);
}
static int sr_compatible(const struct lan_plan *lan,const struct profile *wan){
    struct sr_table t;
    if(!sr_read(&t))return 0;
    for(unsigned i=0;i<t.n;i++)
        if(t.rows[i].active&&!sr_fits(t.rows+i,lan,wan))return 0;
    return 1;
}
static int sr_restore_boot(void){
    struct sr_table t;
    struct profile w;
    if(!sr_read(&t))return 0;
    if(!t.n)return 1;
    if(!read_profile(&w)||!sr_compatible(&lan_now,&w))return 0;
    unsigned installed=0,index[SR_LIMIT];
    for(unsigned i=0;i<t.n;i++){
        struct sr_row *r=t.rows+i;
        if(!r->active)continue;
        if(sr_lookup(r)!=0||!sr_ioctl(r,1))goto undo;
        index[installed++]=i;
        if(sr_lookup(r)!=1)goto undo;
    }
    return 1;
undo:
    while(installed)if(!sr_ioctl(t.rows+index[--installed],0))
        fputs("Static route cleanup failed\n",stderr);
    return 0;
}
static int sr_same(const struct sr_row *a,const struct sr_row *b){
    return !memcmp(a,b,sizeof *a);
}
static int sr_mutate(const unsigned char *data){
    struct sr_request q;
    struct sr_table t;
    struct profile w;
    memcpy(&q,data,sizeof q);
    if(!sr_fields(&q))return failed("route_input");
    if(!sr_read(&t))return failed("route_store");
    struct sr_table original=t;
    unsigned index=t.n;
    if(q.op!=1){
        for(index=0;index<t.n;index++)if(sr_same(t.rows+index,&q.before))break;
        if(index==t.n)return failed("route_stale");
    }else{
        if(t.n>=SR_LIMIT)return failed("route_full");
        t.n++;
    }
    if(q.op==3){
        t.n--;
        if(index!=t.n)memmove(t.rows+index,t.rows+index+1,(t.n-index)*sizeof q.before);
    }else{
        if(!read_profile(&w))return failed("route_wan");
        /* A disabled row can be retained across a LAN move, or switched off
         * after loss of its gateway. Validate every new destination and hop. */
        if((q.after.active||q.op==1||memcmp(q.before.dest,q.after.dest,4)||
            memcmp(q.before.mask,q.after.mask,4)||memcmp(q.before.via,q.after.via,4))&&
           !sr_fits(&q.after,&lan_now,&w))return failed("route_network");
        t.rows[index]=q.after;
        if(!sr_unique(&t))return failed("route_duplicate");
    }
    int removed=0,added=0,wrote=0;
    const char *why="route_kernel";
    int unchanged=q.before.active&&q.after.active&&q.before.metric==q.after.metric&&
        !memcmp(q.before.dest,q.after.dest,4)&&!memcmp(q.before.mask,q.after.mask,4)&&
        !memcmp(q.before.via,q.after.via,4);
    if(q.before.active){
        int seen=sr_lookup(&q.before);
        if(seen<0||seen==2||(unchanged&&!seen))return failed("route_conflict");
        if(seen&&!unchanged){
            if(!sr_ioctl(&q.before,0))return failed(why);
            removed=1;
            if(sr_lookup(&q.before)!=0)goto undo;
        }
    }
    if(q.after.active&&!unchanged){
        if(sr_lookup(&q.after)!=0){why="route_conflict";goto undo;}
        if(!sr_ioctl(&q.after,1))goto undo;
        added=1;
        if(sr_lookup(&q.after)!=1)goto undo;
    }
    why="route_store";wrote=1;
    if(!sr_save(&t))goto undo;
    return 1;
undo:
    {
        int ok=1;
        if(added&&(!sr_ioctl(&q.after,0)||sr_lookup(&q.after)!=0))ok=0;
        if(removed&&(!sr_ioctl(&q.before,1)||sr_lookup(&q.before)!=1))ok=0;
        if(wrote){
            struct sr_table now;
            if(!sr_read(&now)||now.n!=original.n||memcmp(now.rows,original.rows,original.n*sizeof q.before))
                if(!sr_save(&original))ok=0;
        }
        restoration=ok?"restored":"incomplete";
        return failed(why);
    }
}
static int sr_json(FILE *out){
    struct sr_table t;
    if(!sr_read(&t))return -1;
    fprintf(out,"{\"schema\":1,\"gateway\":\"%s\",\"mask\":\"%s\",\"forwarding\":%s,\"limit\":%u,\"routes\":[",
        lan_now.address,lan_now.netmask,forwarding(1)?"true":"false",(unsigned)SR_LIMIT);
    for(unsigned i=0;i<t.n;i++){
        struct sr_row *r=t.rows+i;
        char d[16],m[16],g[16];
        int state=sr_lookup(r);
        if(state<0)return -1;
        if(i)fputc(',',out);
        fputs("{\"name\":\"",out);
        for(const char *p=r->name;*p;p++){
            if(*p=='"'||*p=='\\')fputc('\\',out);
            fputc(*p,out);
        }
        fprintf(out,"\",\"destination\":\"%s\",\"mask\":\"%s\",\"gateway\":\"%s\",\"metric\":%u,"
                    "\"active\":%s,\"installed\":%s,\"conflict\":%s}",
                lan_text(lan_word(r->dest),d),lan_text(lan_word(r->mask),m),lan_text(lan_word(r->via),g),
                (unsigned)r->metric,r->active?"true":"false",state==1?"true":"false",state==2?"true":"false");
    }
    fputs("]}",out);
    return ferror(out)?-1:0;
}
