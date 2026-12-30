/* SPDX-License-Identifier: MIT
 * The Broadcom validator is a separate, unmodified extract (see its grant).
 * This private adapter describes only the fields read by the function.
 * It is not a vendor ABI and is never passed to a vendor library. */
#pragma once
#include "lan-plan.h"
#include <stdbool.h>
typedef struct {
    struct { struct { uint16_t ports[2]; } dst; unsigned ipproto; } match;
    struct in_addr ipaddr;
    uint16_t ports[2];
} netconf_nat_t;
#define TRUE true
#define FALSE false
#include "forward-check.inc"
#undef TRUE
#undef FALSE

#define PF_LIMIT 32
#define PF_SLOTS 128
/* Never put unaligned uint16_t fields in the relay record. */
struct pf_row {
    char name[31];
    unsigned char ip[4], ext[4], local[4], proto, active;
};
struct pf_request { unsigned char op; struct pf_row before,after; };
_Static_assert(sizeof(struct pf_row)==45&&sizeof(struct pf_request)==91,"forward record");
static unsigned pf_num(const unsigned char *p){return 256u*p[0]+p[1];}
static inline const char *pf_protocol(unsigned p){return p==1?"tcp":p==2?"udp":"both";}
static int pf_valid(const struct pf_row *r){
    size_t n=strnlen(r->name,sizeof r->name);
    if(!n||n>=sizeof r->name||r->name[0]==' '||r->name[n-1]==' '||
       strspn(r->name,"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz ._-")!=n)return 0;
    for(;n<sizeof r->name;n++)if(r->name[n])return 0;
    if(!r->proto||r->proto>3||r->active>1||!pf_num(r->ext)||!pf_num(r->local))return 0;
    if((r->proto&2)&&pf_num(r->ext)<=68&&pf_num(r->ext+2)>=67)return 0;
    netconf_nat_t v={0};
    memcpy(v.match.dst.ports,r->ext,4);
    memcpy(v.ports,r->local,4);
    memcpy(&v.ipaddr,r->ip,4);
    for(unsigned b=1;b<=2;b*=2)if(r->proto&b){
        v.match.ipproto=b==1?IPPROTO_TCP:IPPROTO_UDP;
        if(!valid_forward_port(&v))return 0;
    }
    return pf_num(r->ext+2)-pf_num(r->ext)<PF_SLOTS;
}
static int pf_fields(const struct pf_request *q){
    const struct pf_row blank={0};
    return q->op>=1&&q->op<=3&&
        (q->op==1?!memcmp(&q->before,&blank,sizeof blank):pf_valid(&q->before))&&
        (q->op==3?!memcmp(&q->after,&blank,sizeof blank):pf_valid(&q->after));
}
static inline const char *pf_span(const unsigned char *p,char b[12]){
    unsigned a=pf_num(p),z=pf_num(p+2);
    if(a==z)snprintf(b,12,"%u",a);
    else snprintf(b,12,"%u-%u",a,z);
    return b;
}
