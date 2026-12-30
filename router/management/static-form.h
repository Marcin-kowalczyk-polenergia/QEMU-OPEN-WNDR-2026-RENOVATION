/* SPDX-License-Identifier: MIT
 * Included after forms.h in the existing authenticated gateway. */
#include "static-row.h"
static int sr_form_row(Form *f,struct sr_row *r){
    if(!json_object_is_type(f,json_type_object)||json_object_object_length(f)!=6)return 0;
    const char *name=str(f,"name"), *dest=str(f,"destination"), *mask=str(f,"mask"), *via=str(f,"gateway");
    Form *metric=field(f,"metric"),*active=field(f,"active");
    if(!name||strlen(name)>30||!dest||!mask||!via||!json_object_is_type(metric,json_type_int)||
       json_object_get_int(metric)<1||json_object_get_int(metric)>15||
       !json_object_is_type(active,json_type_boolean))return 0;
    strcpy(r->name,name);
    r->metric=json_object_get_int(metric);
    r->active=json_object_get_boolean(active);
    return inet_pton(AF_INET,dest,r->dest)==1&&inet_pton(AF_INET,mask,r->mask)==1&&
        inet_pton(AF_INET,via,r->via)==1&&sr_valid(r);
}
static int sr_form(Form *f,unsigned char *out){
    struct sr_request q={0};
    Form *old=NULL,*next=NULL;
    const char *op=str(f,"op");
    if(!op||json_object_object_length(f)!=3||!json_object_object_get_ex(f,"old",&old)||
       !json_object_object_get_ex(f,"new",&next))return 0;
    q.op=!strcmp(op,"add")?1:!strcmp(op,"edit")?2:!strcmp(op,"delete")?3:0;
    if(!q.op||(q.op==1?old!=NULL:!sr_form_row(old,&q.before))||
       (q.op==3?next!=NULL:!sr_form_row(next,&q.after))||!sr_fields(&q))return 0;
    memcpy(out,&q,sizeof q);
    return 1;
}
