/* SPDX-License-Identifier: MIT
 * The guest serves the management panel on the LAN bridge. */
#define _GNU_SOURCE
#include "lan-plan.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include "entropy.h"
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <nettle/pbkdf2.h>
#include <nettle/memops.h>
#include <event2/event.h>
#include <event2/http.h>
#include <event2/buffer.h>
#include <event2/keyvalq_struct.h>
#include <json-c/json.h>
#define BOA_PORT 8081
static char secret[65];
#define SESSION_TOKEN secret
#include "backend.h"
#include "forms.h"
#include "static-form.h"
#include "forward-form.h"
typedef struct evhttp_request Request;
#define JSON "application/json"
#define TEXT "text/plain; charset=utf-8"
static unsigned generation;
static struct {char id[65];time_t until;} sessions[16];
static unsigned cursor;
static time_t clock_s(void){
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))exit(1);
    return t.tv_sec;
}
static void encode(char *dst,const unsigned char *p,size_t n){
    const char hex[]="0123456789abcdef";
    for(size_t i=0;i<n;i++){dst[2*i]=hex[p[i]>>4];dst[2*i+1]=hex[p[i]&15];}
}
static void fresh(char *p){
    unsigned char b[32];random_bytes(b,sizeof b);encode(p,b,sizeof b);p[64]=0;
    explicit_bzero(b,sizeof b);
}
static void reply(Request *r,int status,const char *type,const void *p,size_t n){
    struct evkeyvalq *h=evhttp_request_get_output_headers(r);
    evhttp_add_header(h,"Connection","close");
    evhttp_add_header(h,"Content-Type",type);
    evhttp_add_header(h,"Cache-Control","no-store");
    evhttp_add_header(h,"Referrer-Policy","no-referrer");
    evhttp_add_header(h,"X-Content-Type-Options","nosniff");
    evhttp_add_header(h,"X-Frame-Options","SAMEORIGIN");
    evhttp_add_header(h,"Content-Security-Policy","default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; frame-src 'self'; connect-src 'self'; img-src 'self'; base-uri 'none'; frame-ancestors 'self'; form-action 'none'");
    struct evbuffer *out=evbuffer_new();
    if(!out||evbuffer_add(out,p,n))exit(1);
    evhttp_send_reply(r,status,NULL,out);evbuffer_free(out);
}
static void say(Request *r,int status,const char *s){reply(r,status,TEXT,s,strlen(s));}
static void unavailable(Request *r){say(r,503,"Router service unavailable.");}
static void bad(Request *r){say(r,400,"Invalid request.");}
static void cookie(Request *r,const char *s){
    char buf[160];
    snprintf(buf,sizeof buf,"wndr3k=%s; Path=/; HttpOnly; SameSite=Strict%s",s,*s?"":"; Max-Age=0");
    if(evhttp_add_header(evhttp_request_get_output_headers(r),"Set-Cookie",buf))exit(1);
}
static int identify(const char *s){
    if(!s)return -1;
    const char *found=NULL;
    while(*s){
        while(*s==' ')s++;
        size_t n=strcspn(s,";");
        if(n>=7&&!memcmp(s,"wndr3k=",7)){
            if(found||n!=71)return -1;
            found=s+7;
        }
        s+=n;if(*s)s++;
    }
    if(found)for(int i=0;i<16;i++)
        if(sessions[i].until>clock_s()&&memeql_sec(found,sessions[i].id,64))return i;
    return -1;
}
/* Only a fixed numeric table can address Boa, always at 127.0.0.1.
 * Copy no HTTP headers from Boa and never expose the account-read reply. */
static size_t read_boa(unsigned id,const unsigned char *data,unsigned char **payload){
    size_t n=fetch(id,data);
    if(n<15||(memcmp(body,"HTTP/1.0 200 ",13)&&memcmp(body,"HTTP/1.1 200 ",13)))return 0;
    body[n]=0;
    unsigned char *p=memmem(body,n,"\r\n\r\n",4);
    if(p)p+=4;
    else {p=memmem(body,n,"\n\n",2);if(!p)return 0;p+=2;}
    size_t len=n-(size_t)(p-body);
    for(char *s=(char*)body;s<(char*)p;){
        char *end=memchr(s,'\n',(size_t)((char*)p-s));if(!end)return 0;
        if(!strncasecmp(s,"Content-Length:",15)){
            char *tail;unsigned long k=strtoul(s+15,&tail,10);
            if((tail!=end&&tail!=end-1)||k!=len)return 0;
        }
        if(!strncasecmp(s,"Transfer-Encoding:",18))return 0;
        s=end+1;
    }
    *payload=p;return len;
}
static Form *query(unsigned id,const unsigned char *data){
    unsigned char *p=NULL;
    size_t n=read_boa(id,data,&p);
    Form *o=parse(p,n);
    if(!o)return NULL;
    if(!json_object_is_type(field(o,"schema"),json_type_int)||json_object_get_int(field(o,"schema"))!=1){
        json_object_put(o);return NULL;
    }
    return o;
}
static int accepted(Form *o){
    return o&&json_object_is_type(field(o,"accepted"),json_type_boolean)&&json_object_get_boolean(field(o,"accepted"));
}
/* The LAN listener owns the connection. Never use a supplied header,
 * the local CGI peer, an account name or a guessed address for a login. */
static void audit(Request *request, unsigned char outcome){
    struct evhttp_connection *connection=evhttp_request_get_connection(request);
    if(!connection)return;
    char *peer=NULL;
    ev_uint16_t port=0;
    evhttp_connection_get_peer(connection,&peer,&port);
    unsigned char event[5]={outcome};
    if(!peer||inet_pton(AF_INET,peer,event+1)!=1)return;
    Form *result=query(142,event);
    json_object_put(result);
}
static void digest(const char *s,unsigned char *raw){
    pbkdf2_hmac_sha256(strlen(s),(const uint8_t*)s,600000,16,raw,32,raw+16);
}
static int length(const char *s){
    if(!s)return 0;
    int n=0;
    for(const unsigned char *p=(const unsigned char*)s;*p;p++){
        if(*p<32||*p==127)return 0;
        n+=(*p&0xc0)!=0x80;
    }
    return n<=128?n:0;
}
static void authenticate(Request *r,int change,Form *f,int session){
    const char *pass=str(f,change?"current":"password"),*next=str(f,"new");
    const char *user=str(f,"username"),*confirm=str(f,"confirm");
    if(!length(pass)||json_object_object_length(f)!=(change?3:2)||
        (change?(session<0||length(next)<8||!confirm||strcmp(next,confirm)||!strcmp(pass,next)):!length(user))){
        bad(r);return;
    }
    Form *j=query(136,NULL);
    const char *saved=j?str(j,"verifier"):NULL;
    if(!saved||(*saved&&(strlen(saved)!=96||strspn(saved,"0123456789abcdef")!=96))){
        json_object_put(j);unavailable(r);return;
    }
    unsigned char raw[48]={0},pair[192]={0};
    int ok;
    if(*saved){
        memcpy(pair,saved,96);
        for(int i=0;i<16;i++){
            char byte[]={saved[i*2],saved[i*2+1],0};raw[i]=(unsigned char)strtol(byte,NULL,16);
        }
        digest(pass,raw);
        encode((char*)pair+96,raw,48);
        ok=memeql_sec(pair,pair+96,96);
    }else ok=strlen(pass)==8&&memeql_sec(pass,"password",8);
    json_object_put(j);
    explicit_bzero(raw,sizeof raw);
    if(!change){
        ok=ok&&!strcmp(user,"admin");
        audit(r,ok?1:2);
    }
    if(!ok){say(r,401,"Check your username and password.");return;}
    if(change){
        random_bytes(raw,16);digest(next,raw);encode((char*)pair+96,raw,sizeof raw);
        j=query(137,pair);
        explicit_bzero(pair,sizeof pair);explicit_bzero(raw,sizeof raw);
        ok=accepted(j);json_object_put(j);
        /* A lost acknowledgement can also follow a committed change. */
        explicit_bzero(sessions,sizeof sessions);cookie(r,"");
        if(!ok){unavailable(r);return;}
    }else{
        unsigned i=cursor++%16;
        fresh(sessions[i].id);sessions[i].until=clock_s()+43200;
        cookie(r,sessions[i].id);
    }
    say(r,200,"OK");
}
static void boot_reply(Request *r,int reboot){
    char s[120];
    snprintf(s,sizeof s,"{%s\"generation\":%u}",reboot?"\"schema\":1,\"accepted\":true,":"",generation);
    reply(r,200,JSON,s,strlen(s));
}
/* Tor can be busy for seconds. Share one in-flight status read across
 * open panels and keep the event loop free to handle other pages. */
static Request *service_readers[16];
static unsigned service_count;
static void services_done(Request *res,void *unused){
    (void)unused;
    struct evbuffer *buf=res&&evhttp_request_get_response_code(res)==200?
        evhttp_request_get_input_buffer(res):NULL;
    size_t n=buf?evbuffer_get_length(buf):0;
    const unsigned char *data=n?evbuffer_pullup(buf,-1):NULL;
    while(service_count){
        Request *r=service_readers[--service_count];
        if(data)reply(r,200,JSON,data,n);else unavailable(r);
    }
}
static void services_get(Request *r,const char *path){
    if(service_count>=sizeof service_readers/sizeof *service_readers){unavailable(r);return;}
    service_readers[service_count++]=r;
    if(service_count>1)return;
    struct event_base *base=evhttp_connection_get_base(evhttp_request_get_connection(r));
    struct evhttp_connection *c=evhttp_connection_base_new(base,NULL,"127.0.0.1",BOA_PORT);
    if(!c){services_done(NULL,NULL);return;}
    evhttp_connection_set_max_headers_size(c,4096);
    evhttp_connection_set_max_body_size(c,4096);
    evhttp_connection_set_timeout(c,7);
    Request *req=evhttp_request_new(services_done,NULL);
    if(req){
        char host[32];
        snprintf(host,sizeof host,"127.0.0.1:%u",(unsigned)BOA_PORT);
        struct evkeyvalq *h=evhttp_request_get_output_headers(req);
        if(evhttp_add_header(h,"Host",host)||evhttp_add_header(h,"Connection","close"))
            evhttp_request_free(req);
        else if(!evhttp_make_request(c,req,EVHTTP_REQ_GET,path)){
            evhttp_connection_free_on_completion(c);
            return;
        }
    }
    evhttp_connection_free(c);
    services_done(NULL,NULL);
}
/* Map only the files named in routes.h while /router is accessible.
 * The panel keeps read-only mappings, with no directory or file handles
 * open when the first LAN request arrives. */
static int map_pages(void){
    int dir=open("/router/www",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(dir<0)return -1;
    for(size_t i=0;i<sizeof pages/sizeof *pages;i++){
        struct page *p=&pages[i];
        int fd=openat(dir,p->path+1,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
        struct stat st;
        if(fd>=0&&!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==0&&
           !(st.st_mode&022)&&st.st_size>0&&st.st_size<=MAX_RESPONSE){
            void *data=mmap(NULL,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);
            if(data!=MAP_FAILED){
                p->data=data;
                p->length=st.st_size;
            }
        }
        if(fd>=0)close(fd);
        if(!p->data)fprintf(stderr,"Panel file unavailable: %s\n",p->path);
    }
    return close(dir);
}
static void get(Request *r,const char *path,int auth){
    if(!strcmp(path,"/boot")){boot_reply(r,0);return;}
    if(!strcmp(path,"/"))path="/start.htm";
    if(!auth){
        if(!strcmp(path,"/start.htm"))path="/login.htm";
        if(strcmp(path,"/login.htm")&&strcmp(path,"/auth.js")&&strcmp(path,"/css/worktree.css")&&strcmp(path,"/img/relay.svg")){
            say(r,401,"Sign in to the router.");return;
        }
    }
    for(size_t i=0;i<sizeof pages/sizeof *pages;i++){
        const struct page *p=&pages[i];
        if(strcmp(path,p->path))continue;
        if(p->data)reply(r,200,p->type,p->data,p->length);else unavailable(r);
        return;
    }
    for(unsigned i=0;i<sizeof paths/sizeof paths[0];i++)if(!strcmp(path,paths[i])){
        if(!strcmp(paths[i],"/cgi-bin/services.cgi")){services_get(r,paths[i]);return;}
        unsigned char *p=NULL;size_t n=read_boa(i,NULL,&p);
        if(n)reply(r,200,JSON,p,n);else unavailable(r);
        return;
    }
    say(r,404,"Unknown page.");
}
static void post(Request *r,const char *path,int session,Form *f){
    unsigned id=0;unsigned char d[192]={0};
    if(f){
        if(!strcmp(path,"/login")||!strcmp(path,"/password")){
            authenticate(r,!strcmp(path,"/password"),f,session);return;
        }
        if(!strcmp(path,"/action/route")&&sr_form(f,d))id=143;
        if(!strcmp(path,"/action/forward")&&pf_form(f,d))id=144;
        if(!strcmp(path,"/action/lan")&&lan(f,d))id=140;
        if(!strcmp(path,"/action/internet")&&internet(f,d))id=141;
        if(!strcmp(path,"/action/reservation")&&reserve(f,d))id=135;
    }else if(!strcmp(path,"/logout")){
        explicit_bzero(&sessions[session],sizeof sessions[0]);cookie(r,"");say(r,200,"OK");return;
    }else if(!strcmp(path,"/action/release"))id=139;
    else if(!strncmp(path,"/action/log-filter/",19)){
        const char *p=path+19;
        if(!*p||strlen(p)>3||strspn(p,"0123456789")!=strlen(p)||(*p=='0'&&p[1])||(atoi(p)&~0xbf)){bad(r);return;}
        id=133;d[0]=(unsigned char)atoi(p);
    }else{
        for(unsigned i=0;i<5;i++)if(!strcmp(path,actions[i]))id=128+i;
    }
    if(!id){bad(r);return;}
    unsigned char *p=NULL;size_t n=read_boa(id,d,&p);
    Form *o=parse(p,n);
    if(!o||json_object_get_int(field(o,"schema"))!=1)unavailable(r);
    else if(id==131&&accepted(o))boot_reply(r,1);
    else reply(r,(id>=135&&!accepted(o))?503:200,JSON,p,n);
    json_object_put(o);
}
/* Both HTTP spellings denote exactly the configured IPv4 gateway. */
static int lan_authority(const char *s){
    return s && *s && (!strcmp(s,lan_now.address)||!strcmp(s,lan_now.authority));
}
#include "backup-http.h"
static void serve(Request *r,void *unused){
    (void)unused;
    int method=evhttp_request_get_command(r);
    const char *uri=evhttp_request_get_uri(r);
    const char *names[]={"Host","Origin","Cookie","Content-Length","Content-Type","X-WNDR-Action","Sec-Fetch-Site","Transfer-Encoding"};
    const char *v[8]={0};
    for(struct evkeyval *h=evhttp_request_get_input_headers(r)->tqh_first;h;h=h->next.tqe_next){
        for(int i=0;i<8;i++)if(!strcasecmp(names[i],h->key)){
            if(v[i]){bad(r);return;}v[i]=h->value;
        }
    }
    if(!uri||*uri!='/'||!lan_authority(v[0])||
       (v[1]&&(strncmp(v[1],"http://",7)||!lan_authority(v[1]+7)))||(v[6]&&!strcmp(v[6],"cross-site"))||v[7]){
        say(r,403,"Use the local router address.");return;
    }
    int session=identify(v[2]);
    if(method==EVHTTP_REQ_GET){get(r,uri,session>=0);return;}
    if(method!=EVHTTP_REQ_POST||!v[1]||!v[5]||strcmp(v[5],"1")){say(r,403,"Same-origin action required.");return;}
    if(session<0&&strcmp(uri,"/login")){say(r,401,"Sign in again.");return;}
    struct evbuffer *in=evhttp_request_get_input_buffer(r);
    size_t n=evbuffer_get_length(in);
    char size[32];snprintf(size,sizeof size,"%zu",n);
    if(bk_request(r,uri,in,n,size,v[3],v[4]))return;
    if(!v[3]||strcmp(v[3],size)||n>4096||(n&&(!v[4]||strcmp(v[4],JSON)))){bad(r);return;}
    unsigned char *data=n?evbuffer_pullup(in,-1):NULL;
    Form *f=n?parse(data,n):NULL;
    if(n&&!f)bad(r);else post(r,uri,session,f);
    if(data)explicit_bzero(data,n);
    json_object_put(f);
}
int main(int argc,char **argv){
    signal(SIGPIPE,SIG_IGN);
    int fd=socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0),one=1;
    struct sockaddr_in a={.sin_family=AF_INET};
    if(fd<0||setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one))return 1;
    /* Stable through a service restart. Unrelated to host dates or supervision. */
    FILE *boot=fopen("/proc/sys/kernel/random/boot_id","r");
    if(!boot||fscanf(boot,"%8x",&generation)!=1)return 1;
    fclose(boot);
    if(!generation)generation=1;
    (void)argv;
    if(argc!=1||geteuid()!=0||setsockopt(fd,SOL_SOCKET,SO_BINDTODEVICE,"br0",4))return 1;
    if(!lan_live())return 1;
    a.sin_port=htons(80);a.sin_addr.s_addr=htonl(lan_now.ip);
    /* Bind only to br0 and its live address while still privileged.
     * Failure leaves the relay file alone. No wildcard or fallback. */
    if(bind(fd,(struct sockaddr*)&a,sizeof a)){
        perror("LAN administration bind on br0 port 80");return 1;
    }
    if(map_pages()){perror("Panel directory");return 1;}
    fresh(secret);
    const char *file="/router/relay.token";
    int key=open("/router/relay.new",O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0400);
    if(key<0||fchmod(key,0400)||fullwrite(key,secret,64)||close(key)||rename("/router/relay.new",file))return 1;
    if(setgroups(0,NULL)||setgid(65534)||setuid(65534)||getgroups(0,NULL)!=0||
       getuid()!=65534||geteuid()!=65534||getgid()!=65534||getegid()!=65534||prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0))return 1;
    /* Listen and handle requests only after dropping privileges. */
    struct sockaddr_in bound={0};
    socklen_t len=sizeof bound;
    if(getsockname(fd,(struct sockaddr*)&bound,&len)||len!=sizeof bound||
       bound.sin_family!=AF_INET||bound.sin_addr.s_addr!=a.sin_addr.s_addr||
       bound.sin_port!=a.sin_port||listen(fd,16))return 1;
    struct event_base *base=event_base_new();
    if(!base)return 1;
    struct evhttp *http=evhttp_new(base);
    if(!http)return 1;
    evhttp_set_timeout(http,120);evhttp_set_max_body_size(http,BK_SIZE+32);evhttp_set_max_headers_size(http,16384);
    evhttp_set_gencb(http,serve,NULL);
    if(evhttp_accept_socket(http,fd))return 1;
    return event_base_dispatch(base);
}
