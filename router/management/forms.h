/* SPDX-License-Identifier: MIT
 * The fixed wire formats match the existing 2014-compatible controller.
 * It independently validates every field before committing anything. */
typedef json_object Form;
static Form *parse_limited(const unsigned char *p,size_t n,size_t limit){
    if(!p||!n||n>limit||memchr(p,0,n))return NULL;
    struct json_tokener *t=json_tokener_new_ex(8);
    if(!t)return NULL;
    json_tokener_set_flags(t,JSON_TOKENER_STRICT|JSON_TOKENER_VALIDATE_UTF8);
    Form *j=json_tokener_parse_ex(t,(const char*)p,(int)n);
    if(!json_object_is_type(j,json_type_object)||json_tokener_get_parse_end(t)!=n){
        json_object_put(j);j=NULL;
    }
    json_tokener_free(t);
    return j;
}
static inline Form *parse(const unsigned char *p,size_t n){
    return parse_limited(p,n,16384);
}
static Form *field(Form *j,const char *k){return json_object_object_get(j,k);}
static const char *string(Form *v){
    if(!json_object_is_type(v,json_type_string))return NULL;
    const char *s=json_object_get_string(v);
    return s && strlen(s)==(size_t)json_object_get_string_len(v)?s:NULL;
}
static const char *str(Form *j,const char *k){return string(field(j,k));}
static int hardware(const char *s,unsigned char *d,int dash){
    if(!s||strlen(s)!=17)return 0;
    for(int i=0;i<6;i++){
        if(i)s+=3;
        if(!isxdigit((unsigned char)s[0])||!isxdigit((unsigned char)s[1])||
            (i<5&&s[2]!=':'&&(!dash||s[2]!='-')))return 0;
        char pair[]={s[0],s[1],0};
        d[i]=(unsigned char)strtol(pair,NULL,16);
    }
    return !(d[0]&1)&&memcmp(d,"\0\0\0\0\0\0",6);
}
static int label(const char *s,unsigned char *d,int n,int dots){
    if(!s||strlen(s)>(size_t)n)return 0;
    for(int i=0;s[i];i++){
        if(isalnum((unsigned char)s[i]))continue;
        if(!i||!s[i+1])return 0;
        if(dots&&s[i]=='.'&&isalnum((unsigned char)s[i-1])&&isalnum((unsigned char)s[i+1]))continue;
        if(s[i]!='-')return 0;
    }
    memcpy(d,s,strlen(s));return 1;
}
static int record(Form *r,unsigned char *d){
    if(!json_object_is_type(r,json_type_object)||json_object_object_length(r)!=3)return 0;
    const char *ip=str(r,"ipv4"),*name=str(r,"name");
    unsigned char a[4];
    if(!ip||inet_pton(AF_INET,ip,a)!=1||!lan_local(a)||
       !hardware(str(r,"mac"),d+4,1)||!name||!*name||strlen(name)>20||*name==' '||name[strlen(name)-1]==' ')return 0;
    for(const unsigned char *s=(const unsigned char*)name;*s;s++)if(!isalnum(*s)&&!strchr("._ -",*s))return 0;
    memcpy(d,a,4);memcpy(d+10,name,strlen(name));return 1;
}
static int reserve(Form *f,unsigned char *d){
    const char *op=str(f,"op");
    Form *old=NULL,*newer=NULL;
    if(!op||json_object_object_length(f)!=3||!json_object_object_get_ex(f,"old",&old)||
       !json_object_object_get_ex(f,"new",&newer))return 0;
    d[0]=!strcmp(op,"add")?1:!strcmp(op,"edit")?2:!strcmp(op,"delete")?3:0;
    return d[0]&&(d[0]==1?!old:record(old,d+1))&&(d[0]==3?!newer:record(newer,d+31));
}
static int lan(Form *f,unsigned char *d){
    Form *a=field(f,"first"),*b=field(f,"last"),*en=field(f,"enabled");
    struct lan_plan p=lan_now;
    if(json_object_object_length(f)==6){
        if(!lan_parse(&p,str(f,"ip"),str(f,"netmask")))return 0;
    }else if(json_object_object_length(f)!=4||field(f,"ip")||field(f,"netmask"))return 0;
    if(!json_object_is_type(en,json_type_boolean))return 0;
    uint32_t x,y;
    if(json_object_is_type(a,json_type_int)&&json_object_is_type(b,json_type_int)){
        /* Backward-compatible shorthand for clients on the gateway's /24. */
        int lo=json_object_get_int(a),hi=json_object_get_int(b);
        if(lo<1||lo>254||hi<1||hi>254)return 0;
        x=(p.ip&~255u)|(unsigned)lo;y=(p.ip&~255u)|(unsigned)hi;
    }else{
        if(!string(a)||!string(b)||inet_pton(AF_INET,string(a),d+24)!=1||
           inet_pton(AF_INET,string(b),d+28)!=1)return 0;
        x=lan_word(d+24);y=lan_word(d+28);
    }
    if(!lan_span(&p,x,y)||!label(str(f,"name"),d+3,12,0)||!d[3])return 0;
    if(inet_pton(AF_INET,p.address,d+16)!=1||inet_pton(AF_INET,p.netmask,d+20)!=1)return 0;
    d[0]=json_object_get_boolean(en);d[1]=d[2]=0;lan_put(d+24,x);lan_put(d+28,y);return 1;
}
static int address(const char *s,unsigned char *d){
    return s&&inet_pton(AF_INET,s,d)==1&&*d&&*d!=127&&*d<224;
}
static uint32_t number(const unsigned char *d){uint32_t x;memcpy(&x,d,4);return ntohl(x);}
static int internet(Form *f,unsigned char *d){
    const char *mode=str(f,"mode"),*ip=str(f,"ip"),*mac=str(f,"mac");
    Form *ns=field(f,"servers");
    if(!mode||!ip||!mac||!label(str(f,"hostname"),d+22,60,0)||!label(str(f,"domain"),d+83,60,1)||
       !json_object_is_type(ns,json_type_array)||json_object_array_length(ns)>2)return 0;
    for(size_t i=0;i<json_object_array_length(ns);i++){
        if(!address(string(json_object_array_get_idx(ns,i)),d+14+4*i)||(i&&!memcmp(d+14,d+18,4)))return 0;
        d[13]=1;
    }
    if(*mac){
        if(!hardware(mac,d+144,0))return 0;
        if(!memcmp(d+144,"\x52\x54\x00\x12\x34",5)&&memchr("\x56\x58\x59\x5a",d[149],4))return 0;
    }
    int count=json_object_object_length(f);
    if(!strcmp(mode,"dhcp"))return count==6&&!*ip;
    if(strcmp(mode,"static")||(count!=8&&count!=6)||!d[13]||!address(ip,d+1))return 0;
    const char *mask=count==8?str(f,"netmask"):"255.255.255.0";
    if(!mask||inet_pton(AF_INET,mask,d+5)!=1||!address(count==8?str(f,"gateway"):"10.77.0.2",d+9))return 0;
    uint32_t a=number(d+1),m=number(d+5),g=number(d+9),net=a&m,last=net|~m;
    if(!m||(~m&(~m+1))||~m<3||a==g||net!=(g&m)||a==net||a==last||g==net||g==last)return 0;
    if(!((a^lan_now.ip)&m&lan_now.mask))return 0;
    if(count==6&&(net!=0x0a4d0000||a<net+5))return 0;
    d[0]=1;return 1;
}
