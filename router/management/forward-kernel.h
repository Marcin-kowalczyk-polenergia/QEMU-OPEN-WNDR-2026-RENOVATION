/* SPDX-License-Identifier: MIT
 * Extend the audited flat IPv4 tables ONLY in the dedicated router.
 * No iptables executable, kernel module, vendor libnetconf or shell parsing.
 * The base is captured just after fw-source apply + router-state audit-firewall.
 * Use Linux's legacy table socket API, like the existing policy installer.
 */
#include <linux/netfilter_ipv4/ip_tables.h>
#include <linux/netfilter/nf_conntrack_common.h>
#include <linux/netfilter/xt_state.h>
#include <linux/netfilter/nf_nat.h>
#include <stddef.h>

#define PF_BASE 4096
#define PF_IMAGE_MAX (PF_BASE+256u*(PF_SLOTS+1))
struct pf_base { struct ipt_getinfo info; unsigned char data[PF_BASE]; };
struct pf_seed { uint32_t wan; struct pf_base b[2]; };
struct pf_image { struct ipt_getinfo info; _Alignas(8) unsigned char data[PF_IMAGE_MAX]; };
_Static_assert(sizeof(struct ipt_entry)==112&&sizeof(struct nf_nat_ipv4_multi_range_compat)==20,"legacy ABI");
_Static_assert(offsetof(struct ipt_get_entries,entrytable)==sizeof(struct ipt_get_entries),"GET layout");
_Static_assert(offsetof(struct ipt_replace,entries)==sizeof(struct ipt_replace),"SET layout");

/* Counters change with packets and comefrom changes with the hook walk.
 * Kernel extension pointers are exported as names. Normalize the unused
 * name tail on each read and compare the entire remaining wire image. */
static int pf_name(char *s,unsigned size){
    unsigned n=strnlen(s,size);
    if(n==size)return 0;
    memset(s+n,0,size-n);
    return 1;
}
static int pf_parse(struct pf_image *a,int keep_counters){
    unsigned o=0,count=0;
    while(o<a->info.size){
        if(a->info.size-o<sizeof(struct ipt_entry)||XT_ALIGN(o)!=o)return 0;
        struct ipt_entry *e=(void*)(a->data+o);
        if(e->next_offset>a->info.size-o||e->target_offset<sizeof *e||
           e->target_offset+sizeof(struct xt_entry_target)>e->next_offset||
           XT_ALIGN(e->target_offset)!=e->target_offset)return 0;
        e->comefrom=0;if(!keep_counters)e->counters=(struct xt_counters){0};
        unsigned j=sizeof *e;
        while(j<e->target_offset){
            struct xt_entry_match *m=(void*)((char*)e+j);
            if(j+sizeof *m>e->target_offset||m->u.match_size<sizeof *m||
               j+m->u.match_size>e->target_offset||XT_ALIGN(m->u.match_size)!=m->u.match_size||
               !pf_name(m->u.user.name,sizeof m->u.user.name))return 0;
            j+=m->u.match_size;
        }
        struct xt_entry_target *t=ipt_get_target(e);
        if(j+t->u.target_size!=e->next_offset||!pf_name(t->u.user.name,sizeof t->u.user.name))return 0;
        o+=e->next_offset;count++;
    }
    return count==a->info.num_entries;
}
static int pf_clean(struct pf_image *a){return pf_parse(a,0);}
static int pf_read_image(int fd,int nat,struct pf_image *out,int keep_counters){
    struct ipt_getinfo *h=&out->info;
    const char *table=nat?"nat":"filter";
    memset(h,0,sizeof *h);
    strcpy(h->name,table);
    socklen_t len=sizeof *h;
    if(getsockopt(fd,IPPROTO_IP,IPT_SO_GET_INFO,h,&len)||len!=sizeof *h||
       !h->size||h->size>PF_IMAGE_MAX||h->valid_hooks!=(nat?27u:14u)||
       strncmp(h->name,table,sizeof h->name)||h->num_entries>PF_SLOTS+16)return 0;
    for(unsigned i=0;i<NF_INET_NUMHOOKS;i++){
        if(!(h->valid_hooks&(1u<<i)))h->hook_entry[i]=h->underflow[i]=0;
        else if(h->hook_entry[i]>h->underflow[i]||h->underflow[i]>=h->size)return 0;
    }
    len=sizeof(struct ipt_get_entries)+h->size;
    struct ipt_get_entries *g=calloc(1,len);
    if(!g)return 0;
    strcpy(g->name,table);g->size=h->size;
    int ok=!getsockopt(fd,IPPROTO_IP,IPT_SO_GET_ENTRIES,g,&len)&&len==sizeof *g+h->size&&g->size==h->size;
    if(ok)memcpy(out->data,g->entrytable,h->size);
    free(g);
    return ok&&pf_parse(out,keep_counters);
}
static int pf_get(int fd,int nat,struct pf_image *out){
    return pf_read_image(fd,nat,out,0);
}
static int pf_equal(const struct pf_image *x,const struct pf_image *y){
    return !memcmp(&x->info,&y->info,sizeof x->info)&&!memcmp(x->data,y->data,x->info.size);
}
static int pf_set(int fd,const struct pf_image *prior,const struct pf_image *next){
    const struct ipt_getinfo *h=&next->info;
    struct ipt_replace *x=calloc(1,sizeof *x+h->size);
    if(!x)return 0;
    strcpy(x->name,h->name);x->size=h->size;
    x->valid_hooks=h->valid_hooks;x->num_entries=h->num_entries;
    memcpy(x->hook_entry,h->hook_entry,sizeof h->hook_entry);
    memcpy(x->underflow,h->underflow,sizeof h->underflow);
    x->num_counters=prior->info.num_entries;
    x->counters=calloc(x->num_counters,sizeof *x->counters);
    memcpy(x->entries,next->data,h->size);
    int ok=x->counters&&!setsockopt(fd,IPPROTO_IP,IPT_SO_SET_REPLACE,x,sizeof *x+h->size);
    if(!ok)perror("IPv4 table replacement");
    free(x->counters);free(x);
    return ok;
}
static void pf_iface(char *dev,unsigned char *mask,const char *name){
    strcpy(dev,name);memset(mask,255,strlen(name)+1);
}
static unsigned pf_rule(unsigned char *buf,int nat,uint32_t wan,const struct pf_row *r,unsigned proto,unsigned offset){
    memset(buf,0,256);
    struct ipt_entry *e=(void*)buf;
    unsigned o=sizeof *e;
    pf_iface(e->ip.iniface,e->ip.iniface_mask,"eth1");
    if(!r){
        /* The Malta kernel includes xt_state but lacks xt_conntrack.
         * Refuse new WAN traffic addressed directly to the LAN subnet
         * before doing any translation. FORWARD sees post-DNAT addresses. */
        e->ip.dst.s_addr=htonl(lan_now.ip&lan_now.mask);
        e->ip.dmsk.s_addr=htonl(lan_now.mask);
    }else{
        e->ip.proto=proto;
        e->ip.dst.s_addr=nat?wan:htonl(lan_word(r->ip));
        e->ip.dmsk.s_addr=UINT32_MAX;
        struct xt_entry_match *m=(void*)(buf+o);
        unsigned p=pf_num(nat?r->ext:r->local)+offset;
        if(proto==IPPROTO_TCP){
            struct xt_tcp *t=(void*)m->data;
            strcpy(m->u.user.name,"tcp");m->u.match_size=XT_ALIGN(sizeof *m+sizeof *t);
            t->spts[1]=65535;t->dpts[0]=t->dpts[1]=p;
        }else{
            struct xt_udp *u=(void*)m->data;
            strcpy(m->u.user.name,"udp");m->u.match_size=XT_ALIGN(sizeof *m+sizeof *u);
            u->spts[1]=65535;u->dpts[0]=u->dpts[1]=p;
        }
        o+=m->u.match_size;
        if(!nat){
            pf_iface(e->ip.outiface,e->ip.outiface_mask,"br0");
            m=(void*)(buf+o);
            struct xt_state_info *s=(void*)m->data;
            strcpy(m->u.user.name,"state");m->u.match_size=XT_ALIGN(sizeof *m+sizeof *s);
            s->statemask=XT_STATE_BIT(IP_CT_NEW);o+=m->u.match_size;
        }
    }
    e->target_offset=o;
    struct xt_entry_target *t=(void*)(buf+o);
    if(nat&&r){
        struct nf_nat_ipv4_multi_range_compat *range=(void*)t->data;
        strcpy(t->u.user.name,"DNAT");t->u.target_size=XT_ALIGN(sizeof *t+sizeof *range);
        range->rangesize=1;
        range->range[0].flags=NF_NAT_RANGE_MAP_IPS|NF_NAT_RANGE_PROTO_SPECIFIED;
        range->range[0].min_ip=range->range[0].max_ip=htonl(lan_word(r->ip));
        range->range[0].min.all=range->range[0].max.all=htons(pf_num(r->local)+offset);
    }else{
        struct xt_standard_target *s=(void*)t;
        t->u.target_size=XT_ALIGN(sizeof *s);
        s->verdict=-(int)(r?NF_ACCEPT:NF_DROP)-1;
    }
    e->next_offset=o+t->u.target_size;
    return e->next_offset;
}
static int pf_image_make(struct pf_image *d,const struct pf_base *base,int nat,uint32_t wan,const struct pf_table *table){
    d->info=base->info;
    unsigned hook=nat?NF_INET_PRE_ROUTING:NF_INET_FORWARD;
    unsigned split=d->info.underflow[hook];
    if(split>=d->info.size||d->info.size>PF_BASE||XT_ALIGN(split)!=split)return 0;
    memcpy(d->data,base->data,split);
    unsigned delta=0,count=0;
    for(unsigned i=0;wan&&i<table->n;i++){
        const struct pf_row *r=table->rows+i;
        if(!r->active)continue;
        if(!count&&nat)delta=pf_rule(d->data+split,1,wan,NULL,0,0);
        for(unsigned b=1;b<=2;b*=2)if(r->proto&b){
            for(unsigned k=0;k<=pf_num(r->ext+2)-pf_num(r->ext);k++){
                if(++count>PF_SLOTS)return 0;
                delta+=pf_rule(d->data+split+delta,nat,wan,r,b==1?IPPROTO_TCP:IPPROTO_UDP,k);
            }
        }
    }
    memcpy(d->data+split+delta,base->data+split,d->info.size-split);
    d->info.num_entries+=count+!!(nat&&count);d->info.size+=delta;
    for(unsigned i=0;i<NF_INET_NUMHOOKS;i++)if(d->info.valid_hooks&(1u<<i)){
        if(d->info.hook_entry[i]>split)d->info.hook_entry[i]+=delta;
        if(d->info.underflow[i]>=split)d->info.underflow[i]+=delta;
    }
    return pf_clean(d);
}
