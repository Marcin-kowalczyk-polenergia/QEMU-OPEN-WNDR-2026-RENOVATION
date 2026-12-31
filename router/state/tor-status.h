/* SPDX-License-Identifier: MIT
 * Use Tor's own circuit and bootstrap state. Only query the supervised
 * process on its private socket. Never forward control replies to a client. */
#include <sys/un.h>
#include <sys/socket.h>
#include <poll.h>
#include <time.h>

enum tor_info { TOR_SUMMARY, TOR_CIRCUITS };

static int tor_getinfo(int fd,enum tor_info what,char *reply,size_t capacity)
{
    struct sockaddr_un peer={.sun_family=AF_UNIX,.sun_path=TOR_DIR "/control"};
    struct ucred owner;
    socklen_t len=sizeof owner;
    if(connect(fd,(struct sockaddr *)&peer,sizeof peer) ||
       getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&owner,&len) ||
       len!=sizeof owner || owner.uid!=TOR_UID || (unsigned)owner.pid!=tor_leader)
        return -1;

    unsigned char cookie[32];
    struct stat st;
    int file=open(TOR_DIR "/control_auth_cookie",O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(file<0)return -1;
    int ok=!fstat(file,&st)&&S_ISREG(st.st_mode)&&st.st_uid==TOR_UID&&
           !(st.st_mode&077)&&st.st_size==32&&read(file,cookie,32)==32;
    close(file);
    if(!ok)return -1;
    char cmd[192]="AUTHENTICATE ";
    for(unsigned i=0;i<32;i++)snprintf(cmd+13+2*i,3,"%02x",cookie[i]);
    strcat(cmd,what==TOR_CIRCUITS
        ?"\r\nGETINFO circuit-status stream-status\r\n"
        :"\r\nGETINFO status/circuit-established status/bootstrap-phase\r\n");
    ssize_t n=(ssize_t)strlen(cmd);
    if(send(fd,cmd,n,MSG_NOSIGNAL)!=n)return -1;

    /* Bound the whole read, even if a reply is fragmented. */
    struct pollfd p={.fd=fd,.events=POLLIN};
    struct timespec begin,now;
    size_t used=0;
    if(clock_gettime(CLOCK_MONOTONIC,&begin))return -1;
    while(used<capacity-1){
        if(clock_gettime(CLOCK_MONOTONIC,&now))return -1;
        long ms=(long)(now.tv_sec-begin.tv_sec)*1000+(now.tv_nsec-begin.tv_nsec)/1000000;
        if(ms<0||ms>=400||poll(&p,1,400-ms)<=0)return -1;
        n=recv(fd,reply+used,capacity-1-used,0);
        if(n<=0||memchr(reply+used,0,(size_t)n))return -1;
        used+=(size_t)n;
        reply[used]=0;
        if(used>=16&&!memcmp(reply+used-8,"250 OK\r\n",8))
            return memcmp(reply,"250 OK\r\n",8)?-1:0;
    }
    return -1;
}

static int tor_query(int fd,int *progress)
{
    char reply[2048];
    if(tor_getinfo(fd,TOR_SUMMARY,reply,sizeof reply))return -1;
    const char *key="250 OK\r\n250-status/circuit-established=";
    if(strncmp(reply,key,strlen(key)))return -1;
    const char *circuit=reply+strlen(key);
    if((*circuit!='0'&&*circuit!='1')||
       strncmp(circuit+1,"\r\n250-status/bootstrap-phase=",strlen("\r\n250-status/bootstrap-phase=")))return -1;
    const char *field=strstr(circuit," PROGRESS=");
    unsigned value;
    char sep;
    if(!field||sscanf(field," PROGRESS=%3u%c",&value,&sep)!=2||value>100||sep!=' ')return -1;
    *progress=(int)value;
    return *circuit=='1';
}

static const char *tor_status(int observed,unsigned procs,unsigned ports,int *progress)
{
    *progress=-1;
    if(!observed)return "unknown";
    if(proxy_conflict||(ports&UNEXPECTED))return "conflict";
    if(!access(PROXY_FAILED,F_OK))return "failed";
    if(access(PROXY_REQUEST,F_OK)){
        if(errno!=ENOENT)return "unknown";
        if(!access(PROXY_ACTIVE,F_OK))return "stopping";
        return (procs&PROC_TOR_GROUP)||ports?"partial":"stopped";
    }
    if(!proxy_local(procs,ports))return "starting";
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(fd<0)return "unknown";
    int circuit=tor_query(fd,progress);
    close(fd);
    if(circuit<0)return "unknown";
    if(*progress<100)return "connecting";
    return circuit?"ready":"disconnected";
}
