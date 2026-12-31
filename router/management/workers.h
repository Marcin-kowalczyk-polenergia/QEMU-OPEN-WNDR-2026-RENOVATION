/* SPDX-License-Identifier: MIT
 * The launcher starts before the LAN socket exists. Its only input is a
 * one-byte index on an inherited socket. It chooses the program, arguments
 * and descriptors itself. Only the unprivileged panel handles HTTP. */
#include <poll.h>
#include <sys/signalfd.h>
#include <sys/wait.h>

static int launcher;
static const struct {
    const char *path, *program, *arg;
} readers[] = {
    { "/cgi-bin/state.cgi",         "/router/bin/router-state",     "all" },
    { "/cgi-bin/services.cgi",      "/router/bin/router-state",     "services" },
    { "/cgi-bin/logs.cgi",          "/router/bin/router-control",   "logs" },
    { "/cgi-bin/wan-status.cgi",    "/router/bin/router-wan-probe", "--status" },
    { "/cgi-bin/dhcp.cgi",          "/router/bin/router-control",   "dhcp" },
    { "/cgi-bin/config.cgi",        "/router/bin/router-control",   "config" },
    { "/cgi-bin/static-routes.cgi", "/router/bin/router-control",   "routes" },
    { "/cgi-bin/forwards.cgi",      "/router/bin/router-control",   "forwards" }
};
#define READERS (sizeof readers/sizeof *readers)
#define ACTION_JOB 128

/* A private stream per job allows the Tor reader to finish independently.
 * The launcher sends one endpoint to the panel, never the other way round. */
union rights {
    struct cmsghdr align;
    char data[CMSG_SPACE(sizeof(int))];
};
static int give_stream(int channel,int fd){
    unsigned char ok=fd>=0;
    struct iovec byte={&ok,1};
    union rights rights={0};
    struct msghdr m={.msg_iov=&byte,.msg_iovlen=1};
    if(ok){
        m.msg_control=rights.data;
        m.msg_controllen=sizeof rights.data;
        struct cmsghdr *c=CMSG_FIRSTHDR(&m);
        c->cmsg_level=SOL_SOCKET;
        c->cmsg_type=SCM_RIGHTS;
        c->cmsg_len=CMSG_LEN(sizeof fd);
        memcpy(CMSG_DATA(c),&fd,sizeof fd);
    }
    ssize_t n;
    do n=sendmsg(channel,&m,MSG_NOSIGNAL);while(n<0&&errno==EINTR);
    return n==1;
}
static void run_job(unsigned char id,int fd){
    sigset_t empty;
    sigemptyset(&empty);
    if(sigprocmask(SIG_SETMASK,&empty,NULL)||dup2(fd,STDOUT_FILENO)<0)_exit(126);
    if(id==ACTION_JOB){
        if(dup2(fd,STDIN_FILENO)<0)_exit(126);
        execl("/router/bin/router-control","router-control","action",(char *)NULL);
    }else{
        alarm(115);
        execl(readers[id].program,readers[id].program,readers[id].arg,(char *)NULL);
    }
    _exit(127);
}
static void launch_jobs(int channel){
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask,SIGCHLD);
    if(signal(SIGCHLD,SIG_DFL)==SIG_ERR||sigprocmask(SIG_BLOCK,&mask,NULL))_exit(1);
    int deaths=signalfd(-1,&mask,SFD_CLOEXEC);
    if(deaths<0)_exit(1);
    struct pollfd fds[]={{channel,POLLIN,0},{deaths,POLLIN,0}};
    unsigned live=0;
    for(;;){
        if(poll(fds,2,-1)<0){if(errno==EINTR)continue;break;}
        if(fds[1].revents){
            struct signalfd_siginfo info;
            if(read(deaths,&info,sizeof info)!=sizeof info)break;
            while(waitpid(-1,NULL,WNOHANG)>0)live--;
        }
        if(!fds[0].revents)continue;
        unsigned char id;
        if(recv(channel,&id,1,MSG_TRUNC)!=1)break;
        int pair[2],reply=-1;
        if((id<READERS||id==ACTION_JOB)&&live<16&&
           !socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair)){
            pid_t pid=fork();
            if(pid==0)run_job(id,pair[1]);
            close(pair[1]);
            if(pid>0){live++;reply=pair[0];}else close(pair[0]);
        }
        int sent=give_stream(channel,reply);
        if(reply>=0)close(reply);
        if(!sent)break;
    }
    _exit(0);
}
static void launcher_gone(int sig){
    /* PID 1 supervises the pair as a unit. */
    (void)sig;
    _exit(1);
}
static int start_launcher(char *name){
    int pair[2];
    if(socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair))return -1;
    /* This timeout covers passing a descriptor only. Each worker runs
     * independently, with the original panel timeouts for its reply. */
    struct timeval limit={7,0};
    if(setsockopt(pair[0],SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit)||
       setsockopt(pair[0],SOL_SOCKET,SO_SNDTIMEO,&limit,sizeof limit))return -1;
    struct sigaction action={.sa_handler=launcher_gone,.sa_flags=SA_NOCLDSTOP};
    sigemptyset(&action.sa_mask);
    if(sigaction(SIGCHLD,&action,NULL))return -1;
    pid_t parent=getpid();
    pid_t pid=fork();
    if(pid<0)return -1;
    if(pid==0){
        close(pair[0]);
        if(prctl(PR_SET_PDEATHSIG,SIGKILL)||getppid()!=parent)_exit(1);
        /* BusyBox ps reads argv[0], while /proc also reports the task name. */
        const char role[]="panel-workers";
        prctl(PR_SET_NAME,role,0,0,0);
        if(strlen(name)>=sizeof role-1){
            memset(name,0,strlen(name));
            memcpy(name,role,sizeof role);
        }
        launch_jobs(pair[1]);
    }
    close(pair[1]);
    launcher=pair[0];
    return 0;
}
static int open_job(unsigned char id){
    unsigned char ok;
    union rights rights;
    struct iovec byte={&ok,1};
    struct msghdr msg={.msg_iov=&byte,.msg_iovlen=1,
                       .msg_control=rights.data,.msg_controllen=sizeof rights.data};
    if(send(launcher,&id,1,MSG_NOSIGNAL)!=1)return -1;
    ssize_t n;
    do n=recvmsg(launcher,&msg,MSG_CMSG_CLOEXEC);while(n<0&&errno==EINTR);
    /* An interrupted handoff must never be reused by the next request. */
    if(n!=1)_exit(1);
    if(!ok)return -1;
    struct cmsghdr *c=CMSG_FIRSTHDR(&msg);
    if(!c||c->cmsg_type!=SCM_RIGHTS||c->cmsg_level!=SOL_SOCKET||
       c->cmsg_len!=CMSG_LEN(sizeof(int)))_exit(1);
    int fd;
    memcpy(&fd,CMSG_DATA(c),sizeof fd);
    return fd;
}
