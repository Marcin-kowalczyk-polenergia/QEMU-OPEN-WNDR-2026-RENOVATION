/* SPDX-License-Identifier: MIT
 * Called only after login and the normal Origin and action header checks. */
static int bk_request(Request *r,const char *uri,struct evbuffer *in,size_t n,
                      const char *size,const char *length,const char *type){
    unsigned id=!strcmp(uri,"/action/backup")?145:
        !strcmp(uri,"/action/restore-preview")?146:
        !strcmp(uri,"/action/restore")?147:
        !strcmp(uri,"/action/restore-status")?148:0;
    if(!id)return 0;
    if(n!=payload_length(id)||!length||strcmp(length,size)||
       (n&&(!type||strcmp(type,"application/octet-stream")))){bad(r);return 1;}
    unsigned char *data=n?evbuffer_pullup(in,-1):NULL,*p=NULL;
    if(n&&!data){bad(r);return 1;}
    size_t len=read_worker(id,data,&p);
    if(data)explicit_bzero(data,n);
    if(id==145){
        if(len==BK_SIZE&&!memcmp(p,BK_TAG,sizeof BK_TAG)){
            evhttp_add_header(evhttp_request_get_output_headers(r),"Content-Disposition",
                "attachment; filename=" BK_FILENAME);
            reply(r,200,"application/octet-stream",p,len);
        }else unavailable(r);
    }else{
        Form *o=len?parse(p,len):NULL;
        if(!o||json_object_get_int(field(o,"schema"))!=1)unavailable(r);
        else if(id==147&&accepted(o))boot_reply(r,1);
        else reply(r,id==148||accepted(o)?200:409,JSON,p,len);
        if(o)json_object_put(o);
    }
    if(p)explicit_bzero(p,len);
    return 1;
}
