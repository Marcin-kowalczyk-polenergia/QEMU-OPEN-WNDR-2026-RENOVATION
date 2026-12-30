/* SPDX-License-Identifier: MIT */
#include "forward-row.h"
static int pf_pair(const char *s,unsigned char *p){
    if(!s||!*s||strlen(s)>11)return 0;
    for(int i=0;i<2;++i){
        size_t n=strspn(s,"0123456789");
        if(!n||n>5||*s=='0')return 0;
        unsigned v=0;
        while(n--)v=v*10+(*s++-'0');
        if(v>65535)return 0;
        p[0]=v>>8;p[1]=v;p+=2;
        if(!i){if(!*s){memcpy(p,p-2,2);return 1;}if(*s++!='-')return 0;}
    }
    return !*s;
}
static int pf_unpack(Form *f,struct pf_row *r){
    if(!json_object_is_type(f,json_type_object)||json_object_object_length(f)!=6)return 0;
    const char *name=str(f,"name"),*proto=str(f,"protocol"),*ip=str(f,"address");
    Form *a=field(f,"active");
    if(!name||strlen(name)>30||!proto||!ip||inet_pton(AF_INET,ip,r->ip)!=1||
        !pf_pair(str(f,"external"),r->ext)||!pf_pair(str(f,"internal"),r->local)||
        !json_object_is_type(a,json_type_boolean))return 0;
    strcpy(r->name,name);
    r->active=json_object_get_boolean(a);
    r->proto=!strcmp(proto,"tcp")?1:!strcmp(proto,"udp")?2:!strcmp(proto,"both")?3:0;
    return pf_valid(r);
}
static int pf_form(Form *f,unsigned char *out){
    struct pf_request q={0};
    Form *old=NULL,*next=NULL;
    const char *op=str(f,"op");
    if(!op||json_object_object_length(f)!=3||!json_object_object_get_ex(f,"old",&old)||
       !json_object_object_get_ex(f,"new",&next))return 0;
    q.op=!strcmp(op,"add")?1:!strcmp(op,"edit")?2:!strcmp(op,"delete")?3:0;
    if(!q.op||(q.op==1?old!=NULL:!pf_unpack(old,&q.before))||
       (q.op==3?next!=NULL:!pf_unpack(next,&q.after))||!pf_fields(&q))return 0;
    memcpy(out,&q,sizeof q);
    return 1;
}
