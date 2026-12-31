/* SPDX-License-Identifier: MIT
 * Only query the supervised process on its private socket. Raw replies
 * belong on the operator console. Web consumers get selected fields.
 */
#include <sys/un.h>
#include <sys/socket.h>
#include <poll.h>
#include <time.h>

enum tor_info { TOR_SUMMARY, TOR_CIRCUITS, TOR_DETAIL };

static const char *tor_exchange(int fd,enum tor_info what,char *reply,size_t capacity)
{
    struct sockaddr_un peer={.sun_family=AF_UNIX,.sun_path=TOR_DIR "/control"};
    struct ucred owner;
    socklen_t len=sizeof owner;
    if(connect(fd,(struct sockaddr *)&peer,sizeof peer))return "Control socket connect failed";
    if(getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&owner,&len)||
       len!=sizeof owner||owner.uid!=TOR_UID||(unsigned)owner.pid!=tor_leader)
        return "Control socket owner mismatch";

    unsigned char cookie[32];
    struct stat st;
    int file=open(TOR_DIR "/control_auth_cookie",O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(file<0)return "Control cookie unavailable";
    int ok=!fstat(file,&st)&&S_ISREG(st.st_mode)&&st.st_uid==TOR_UID&&
           !(st.st_mode&077)&&st.st_size==32&&read(file,cookie,32)==32;
    close(file);
    if(!ok)return "Control cookie check failed";
    char cmd[224]="AUTHENTICATE ";
    for(unsigned i=0;i<32;i++)snprintf(cmd+13+2*i,3,"%02x",cookie[i]);
    if(what==TOR_CIRCUITS)
        strcat(cmd,"\r\nGETINFO circuit-status stream-status\r\n");
    else if(what==TOR_DETAIL)
        strcat(cmd,"\r\nGETINFO status/circuit-established status/bootstrap-phase status/enough-dir-info network-liveness\r\n");
    else
        strcat(cmd,"\r\nGETINFO status/circuit-established status/bootstrap-phase\r\n");
    ssize_t n=(ssize_t)strlen(cmd);
    if(send(fd,cmd,n,MSG_NOSIGNAL)!=n)return "Control write failed";

    /* A consensus update can occupy the Tor main loop on MIPS.
     * All fragments of a single reply share this deadline. */
    struct pollfd p={.fd=fd,.events=POLLIN};
    struct timespec begin,now;
    const int limit=5000;
    size_t used=0;
    if(clock_gettime(CLOCK_MONOTONIC,&begin))return "Clock read failed";
    while(used<capacity-1){
        if(clock_gettime(CLOCK_MONOTONIC,&now))return "Clock read failed";
        long ms=(now.tv_sec-begin.tv_sec)*1000+(now.tv_nsec-begin.tv_nsec)/1000000;
        int ready=ms>=0&&ms<limit?poll(&p,1,limit-ms):0;
        if(!ready)return "Control timeout";
        if(ready<0&&errno==EINTR)continue;
        if(ready<0)return "Control poll failed";
        n=recv(fd,reply+used,capacity-1-used,0);
        if(n<0&&(errno==EINTR||errno==EAGAIN))continue;
        if(n<0)return "Control read failed";
        if(!n)return "Control socket closed";
        if(memchr(reply+used,0,(size_t)n))return "Invalid control reply";
        used+=(size_t)n;
        reply[used]=0;
        if(used>=8&&memcmp(reply,"250 OK\r\n",8))return "Control authentication failed";
        if(used>=12&&reply[8]>='4'&&reply[8]<='5')return "GETINFO rejected";
        if(used>=16&&!memcmp(reply+used-8,"250 OK\r\n",8))return NULL;
    }
    return "Control reply too large";
}

static const char *tor_getinfo(enum tor_info what,char *reply,size_t capacity)
{
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(fd<0)return "Control socket creation failed";
    const char *error=tor_exchange(fd,what,reply,capacity);
    close(fd);
    return error;
}

struct tor_sample {
    int progress,circuit;
    char tag[48],summary[96],reason[48],count[12];
    const char *error;
};

/* Parse the bootstrap event, not arbitrary fields embedded in warning text.
 * Do not put relay addresses, identities or free-form warnings in the CGI. */
static const char *tor_phase(char *reply,struct tor_sample *s)
{
    char *save,*line,*phase=NULL;
    const char circuit[]="250-status/circuit-established=";
    const char bootstrap[]="250-status/bootstrap-phase=";
    for(line=strtok_r(reply+8,"\r\n",&save);line;line=strtok_r(NULL,"\r\n",&save)){
        if(!strncmp(line,circuit,sizeof circuit-1)){
            const char *v=line+sizeof circuit-1;
            if((*v=='0'||*v=='1')&&!v[1])s->circuit=*v-'0';
        }else if(!strncmp(line,bootstrap,sizeof bootstrap-1))phase=line+sizeof bootstrap-1;
    }
    if(s->circuit<0)return "Invalid circuit status";
    if(!phase)return "Missing bootstrap reply";
    if(!*phase)return "Awaiting bootstrap event";
    char *p=strchr(phase,' ');
    if(!p||strncmp(p," BOOTSTRAP ",11))return "Invalid bootstrap event";
    p+=11;
    while(*p){
        char *eq=strchr(p,'=');
        if(!eq)break;
        *eq=0;
        char *v=eq+1,*end;
        if(*v=='"'){
            end=++v;
            while(*end&&*end!='"'){
                if(*end=='\\'&&end[1])end++;
                end++;
            }
            if(!*end)break;
            *end++=0;
        }else end=v+strcspn(v," ");
        char *next=end;
        if(*end==' ')*next++=0;
        else if(*end)break;
        size_t n=strlen(v);
        if(!strcmp(p,"PROGRESS")&&n&&n<=3&&strspn(v,"0123456789")==n&&atoi(v)<=100)
            s->progress=atoi(v);
        else if(!strcmp(p,"TAG")&&n<sizeof s->tag&&strspn(v,"abcdefghijklmnopqrstuvwxyz_0123456789")==n)
            memcpy(s->tag,v,n+1);
        else if(!strcmp(p,"SUMMARY")&&n<sizeof s->summary)
            memcpy(s->summary,v,n+1);
        else if(!strcmp(p,"REASON")&&n<sizeof s->reason&&strspn(v,"ABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789")==n)
            memcpy(s->reason,v,n+1);
        else if(!strcmp(p,"COUNT")&&n<sizeof s->count&&strspn(v,"0123456789")==n)
            memcpy(s->count,v,n+1);
        p=next;
    }
    if(s->progress<0)return "Missing bootstrap progress";
    return NULL;
}

static const char *tor_status(const char *error,unsigned procs,unsigned ports,struct tor_sample *s)
{
    *s=(struct tor_sample){.progress=-1,.circuit=-1,.error=error};
    if(error)return "unknown";
    if(proxy_conflict||(ports&UNEXPECTED))return "conflict";
    if(!access(PROXY_FAILED,F_OK))return "failed";
    if(access(PROXY_REQUEST,F_OK)){
        if(errno!=ENOENT){s->error="Activation flag unreadable";return "unknown";}
        if(!access(PROXY_ACTIVE,F_OK))return "stopping";
        return (procs&PROC_TOR_GROUP)||ports?"partial":"stopped";
    }
    if(!tor_leader)return "starting";
    char reply[2048];
    s->error=tor_getinfo(TOR_SUMMARY,reply,sizeof reply);
    if(!s->error)s->error=tor_phase(reply,s);
    if(!proxy_local(procs,ports))return "starting";
    if(s->error)return !strcmp(s->error,"Control timeout")?"delayed":"unknown";
    if(s->progress<100)return "connecting";
    return s->circuit?"ready":"disconnected";
}
