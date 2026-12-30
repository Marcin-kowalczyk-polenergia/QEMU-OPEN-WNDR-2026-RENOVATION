/* SPDX-License-Identifier: MIT
 * WNDR wired rehost, 21 Dec 2026. Network byte order throughout. */
#pragma once
#include "lan-plan.h"
#define SR_LIMIT 32
struct sr_row {
    char name[31];
    unsigned char dest[4], mask[4], via[4], metric, active;
};
struct sr_request { unsigned char op; struct sr_row before, after; };
_Static_assert(sizeof(struct sr_row)==45 && sizeof(struct sr_request)==91,"static route wire size");

static inline int sr_zero(const struct sr_row *r){
    const struct sr_row empty={0};
    return !memcmp(r,&empty,sizeof *r);
}
static inline int sr_overlap(uint32_t a,uint32_t m,uint32_t b,uint32_t n){
    return ((a^b)&m&n)==0;
}
static inline int sr_valid(const struct sr_row *r){
    unsigned i=0;
    while(i<sizeof r->name&&r->name[i]){
        if(r->name[i]<32||(unsigned char)r->name[i]>126)return 0;
        i++;
    }
    if(!i||i==sizeof r->name||r->name[0]==' '||r->name[i-1]==' ')return 0;
    for(;i<sizeof r->name;i++)if(r->name[i])return 0;
    uint32_t d=lan_word(r->dest),m=lan_word(r->mask),g=lan_word(r->via);
    if(!m||(~m&(~m+1u))||(d&~m)||!r->metric||r->metric>15||r->active>1)return 0;
    if(sr_overlap(d,m,0,0xff000000u)||sr_overlap(d,m,0x7f000000u,0xff000000u)||
       sr_overlap(d,m,0xa9fe0000u,0xffff0000u)||sr_overlap(d,m,0xe0000000u,0xe0000000u))return 0;
    return (g>>24)==10 || (g>>20)==0xac1u || (g>>16)==0xc0a8u;
}
static inline int sr_fields(const struct sr_request *q){
    return q->op>=1 && q->op<=3 &&
        (q->op==1?sr_zero(&q->before):sr_valid(&q->before)) &&
        (q->op==3?sr_zero(&q->after):sr_valid(&q->after));
}
static inline int sr_on_lan(const struct sr_row *r,const struct lan_plan *lan){
    return lan_client(lan,lan_word(r->via))&&
        !sr_overlap(lan_word(r->dest),lan_word(r->mask),lan->ip,lan->mask);
}
