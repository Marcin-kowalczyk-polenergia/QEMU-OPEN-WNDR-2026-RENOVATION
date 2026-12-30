/* WNDR wired rehost, 2026-12-26. Consolidated the LAN prefix and same-bridge routing changes. */
/* Rehost-only rules for the fixed, dedicated Malta LAN/WAN topology.
 * Uses the original 2014 libnetconf's iptc API, not a replacement IP stack.
 * Kernel UAPI structs; no direct host networking commands. */
#include "lan-plan.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <linux/netfilter_ipv4/ip_tables.h>
#include <linux/netfilter/nf_conntrack_common.h>
#include <linux/netfilter/xt_state.h>
#include <linux/netfilter/nf_nat.h>

/* The original library takes the address of the handle (old libiptc ABI). */
extern void *iptc_init(const char *);
extern void iptc_free(void **);
extern const char *iptc_strerror(int);
extern const char *iptc_first_chain(void **);
extern const char *iptc_next_chain(void **);
extern int iptc_num_rules(const char *, void **);
extern int iptc_builtin(const char *, void *);
extern const char *iptc_get_policy(const char *, struct xt_counters *, void **);
extern int iptc_set_policy(const char *, const char *, struct xt_counters *, void **);
extern int iptc_append_entry(const char *, const struct ipt_entry *, void **);
extern int iptc_commit(void **);
extern const struct ipt_entry *iptc_first_rule(const char *, void **);
extern const struct ipt_entry *iptc_next_rule(const struct ipt_entry *, void **);
extern const char *iptc_get_target(const struct ipt_entry *, void **);

_Static_assert(sizeof(struct ipt_entry) == 112, "old libiptc expects 112-byte ipt_entry");
_Static_assert(offsetof(struct ipt_entry,target_offset) == 88, "old libiptc ABI");
_Static_assert(offsetof(struct ipt_entry,next_offset) == 90, "old libiptc ABI");
_Static_assert(sizeof(struct xt_entry_target) == 32, "old libiptc ABI");
_Static_assert(sizeof(struct nf_nat_ipv4_multi_range_compat) == 20, "MASQUERADE rev 0");

static unsigned char lan_ip[4],lan_mask[4];
#define EST (XT_STATE_BIT(IP_CT_ESTABLISHED) | XT_STATE_BIT(IP_CT_RELATED))
#define NEW (XT_STATE_BIT(IP_CT_NEW))
#define UDP_PROTO 17

static int error(const char *s) {
    int n=errno;
    const char *what=iptc_strerror(n);
    printf("FAIL %s: errno=%d %s\n",s,n,what?what:"unknown");
    return 0;
}
static void iface(char *name, unsigned char *mask, const char *s) {
    if (*s) { strcpy(name,s); memset(mask,255,strlen(s)+1); }
}
/* Exactly one optional match. All memory including UAPI alignment padding
 * is zeroed, and standard verdict names are resolved by original libiptc. */
static int rule(void **h,const char *chain,const char *in,const char *out,
                int src,int dst,unsigned state,int dhcp,const char *target) {
    union { struct ipt_entry align; unsigned char bytes[256]; } r;
    struct ipt_entry *e=(struct ipt_entry *)r.bytes;
    size_t off=sizeof(*e);
    struct xt_entry_target *t;
    memset(&r,0,sizeof(r));
    iface(e->ip.iniface,e->ip.iniface_mask,in);
    iface(e->ip.outiface,e->ip.outiface_mask,out);
    if(src){memcpy(&e->ip.src,lan_ip,4); memcpy(&e->ip.smsk,lan_mask,4);}
    if(dst){memcpy(&e->ip.dst,lan_ip,4); memcpy(&e->ip.dmsk,lan_mask,4);}
    if(state || dhcp){
        struct xt_entry_match *m=(struct xt_entry_match *)(r.bytes+off);
        if(state){
            struct xt_state_info *s=(struct xt_state_info *)m->data;
            strcpy(m->u.user.name,"state");
            m->u.user.match_size=XT_ALIGN(sizeof(*m)+sizeof(*s));
            s->statemask=state;
        }else{
            struct xt_udp *u=(struct xt_udp *)m->data;
            e->ip.proto=UDP_PROTO;
            strcpy(m->u.user.name,"udp");
            m->u.user.match_size=XT_ALIGN(sizeof(*m)+sizeof(*u));
            u->spts[0]=u->spts[1]=67;
            u->dpts[0]=u->dpts[1]=68;
        }
        off+=m->u.user.match_size;
    }
    e->target_offset=off;
    t=(struct xt_entry_target *)(r.bytes+off);
    strcpy(t->u.user.name,target);
    if(!strcmp(target,"MASQUERADE")){
        struct nf_nat_ipv4_multi_range_compat *range=(void *)t->data;
        t->u.user.target_size=XT_ALIGN(sizeof(*t)+sizeof(*range));
        range->rangesize=1;
    }else{
        t->u.user.target_size=XT_ALIGN(sizeof(struct xt_standard_target));
    }
    e->next_offset=off+t->u.user.target_size;
    if(e->next_offset>sizeof(r.bytes)) return 0;
    if(!iptc_append_entry(chain,e,h)) return error(chain);
    return 1;
}
/* Never flush existing configuration. This first proof is deliberately
 * restricted to pristine tables in the rehosted guest. */
static int pristine(void **h,const char *table) {
    const char *c; unsigned count=0;
    struct xt_counters ignored;
    for(c=iptc_first_chain(h);c;c=iptc_next_chain(h)){
        const char *p=iptc_get_policy(c,&ignored,h);
        if(!iptc_builtin(c,*h)||!p||strcmp(p,"ACCEPT")||iptc_num_rules(c,h)!=0){
            printf("REFUSED %s/%s is not pristine; no existing rules overwritten\n",table,c);
            return 0;
        }
        count++;
    }
    if(count!=(!strcmp(table,"filter")?3u:4u)){
        printf("REFUSED unexpected %s chain count %u\n",table,count); return 0;
    }
    return 1;
}
static int show_table(const char *table, int verbose) {
    void *h=iptc_init(table); const char *c; struct xt_counters counters;
    if(!h)return error(table);
    for(c=iptc_first_chain(&h);c;c=iptc_next_chain(&h)){
        const char *p=iptc_get_policy(c,&counters,&h);
        const struct ipt_entry *e; unsigned n=0;
        int count=iptc_num_rules(c,&h);
        if(verbose) printf("%s/%s policy=%s rules=%d\n",table,c,p?p:"-",count);
        for(e=iptc_first_rule(c,&h);e;e=iptc_next_rule(e,&h)){
            const char *t=iptc_get_target(e,&h);
            const char *match="-";
            if(e->target_offset>sizeof(*e))match=((const struct xt_entry_match *)e->elems)->u.user.name;
            if(verbose) printf("  %u in=%s out=%s match=%s target=%s packets=%llu bytes=%llu\n",
                ++n,e->ip.iniface,e->ip.outiface,match,t?t:"?",
                (unsigned long long)e->counters.pcnt,(unsigned long long)e->counters.bcnt);
        }
    }
    iptc_free(&h);
    return 1;
}
static int apply(void) {
    void *f=iptc_init("filter"),*n=0;
    if(!f)return error("open filter");
    n=iptc_init("nat");
    if(!n){error("open nat"); goto fail;}
    if(!pristine(&f,"filter")||!pristine(&n,"nat"))goto fail;
    if(!iptc_set_policy("FORWARD","DROP",0,&f)){error("FORWARD policy");goto fail;}
    /* Router-originated connections and DHCP replies on WAN only. */
    if(!rule(&f,"INPUT","eth1","",0,0,EST,0,"ACCEPT") ||
       !rule(&f,"INPUT","eth1","",0,0,0,1,"ACCEPT") ||
       !rule(&f,"INPUT","eth1","",0,0,0,0,"DROP") ||
       /* Legitimate outbound LAN traffic and established return traffic. */
       !rule(&f,"FORWARD","br0","eth1",1,0,NEW|EST,0,"ACCEPT") ||
       !rule(&f,"FORWARD","eth1","br0",0,1,EST,0,"ACCEPT") ||
       !rule(&f,"FORWARD","br0","br0",1,0,NEW|EST,0,"ACCEPT") ||
       !rule(&f,"FORWARD","br0","br0",0,1,EST,0,"ACCEPT") ||
       !rule(&n,"POSTROUTING","","eth1",1,0,0,0,"MASQUERADE"))goto fail;
    /* Filter first, then NAT. Successful old iptc_commit consumes handle.
     * A failed commit may have partially changed its own table; caller must
     * leave forwarding off and inspect instead of blindly retrying. */
    if(!iptc_commit(&f)){error("commit filter");return 0;}
    f=0;
    if(!iptc_commit(&n)){error("commit nat");return 0;}
    n=0;
    return 1;
fail:
    if(n)iptc_free(&n);
    if(f)iptc_free(&f);
    return 0;
}
int main(int argc,char **argv){
    if(!lan_live())return 1;
    uint32_t network=htonl(lan_now.ip&lan_now.mask),mask=htonl(lan_now.mask);
    memcpy(lan_ip,&network,4);memcpy(lan_mask,&mask,4);
    if(argc==2 && (!strcmp(argv[1],"show") || !strcmp(argv[1],"check"))) {
        int verbose=!strcmp(argv[1],"show");
        return show_table("filter",verbose)&&show_table("nat",verbose)?0:1;
    }
    if(argc==2 && !strcmp(argv[1],"apply")) return apply()?0:1;
    puts("Usage: fw-rules show|check|apply (fixed guest topology only)");
    return 2;
}
