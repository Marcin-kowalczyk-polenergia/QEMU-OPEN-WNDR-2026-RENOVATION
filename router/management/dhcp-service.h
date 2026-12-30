/* SPDX-License-Identifier: MIT
 * The firmware ships one executable under two names. SIGUSR1 means
 * "save leases" for udhcpd and "renew" for udhcpc. Check both argv and
 * the executable before using a Linux 6.1 process descriptor.
 */
#ifndef STATE_ROOT
#define STATE_ROOT ""
#endif
#include "dhcp-paths.h"
#include <poll.h>
enum dhcp_role { WAN_CLIENT, LAN_SERVER };
static int dhcp_signal(enum dhcp_role role,int sig){
    int allowed=sig==SIGUSR1||(role==WAN_CLIENT&&sig==SIGUSR2);
#ifdef WNDR_MANAGED
    if(role==WAN_CLIENT&&(sig==SIGTERM||sig==0))allowed=1;
#ifdef WNDR_SOURCE_DHCP
    if(role==LAN_SERVER&&sig==0)allowed=1;
#endif
#endif
    if(!allowed)return 0;
#if defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
    static const char lan[]=DHCP_DIR "udhcpd\0/tmp/rehost-udhcpd.conf";
    static const char wan[]=DHCP_DIR "udhcpc\0-f\0-i\0eth1\0-p\0/tmp/rehost-udhcpc.pid\0-s\0/rehost/wan-dhcp-event";
    const int server=role==LAN_SERVER;
    const char *args=server?lan:wan;
    size_t len=server?sizeof lan:sizeof wan;
    FILE *f=fopen(server?STATE_ROOT "/tmp/rehost-udhcpd.pid":STATE_ROOT "/tmp/rehost-udhcpc.pid","r");
    if(!f)return 0;
    char data[512],path[sizeof(STATE_ROOT)+64],*end;
    int ok=fgets(data,sizeof data,f)&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);
    if(!ok||data[0]<'1'||data[0]>'9')return 0;
    errno=0;
    long pid=strtol(data,&end,10);
    if(errno||pid<=1||pid>INT_MAX||(*end&&strcmp(end,"\n")))return 0;
    int fd=(int)syscall(SYS_pidfd_open,(pid_t)pid,0);
    if(fd<0)return 0;
    struct stat target,actual,owner;
    snprintf(path,sizeof path,STATE_ROOT "/proc/%ld",pid);
    ok=!stat(path,&owner)&&owner.st_uid==SERVER_UID;
    snprintf(path,sizeof path,STATE_ROOT "/proc/%ld/exe",pid);
    ok=ok&&!stat(path,&actual)&&!stat(server?STATE_ROOT DHCP_DIR "udhcpd":STATE_ROOT DHCP_DIR "udhcpc",&target)&&
        actual.st_dev==target.st_dev&&actual.st_ino==target.st_ino;
    snprintf(path,sizeof path,STATE_ROOT "/proc/%ld/cmdline",pid);
    if(ok&&(f=fopen(path,"r"))!=NULL){
        size_t n=fread(data,1,sizeof data,f);
        ok=!ferror(f)&&n==len&&!memcmp(data,args,len);
#ifdef WNDR_MANAGED
        if(!server&&!ferror(f)&&n>=len+5&&n<=len+64&&!memcmp(data,wan,len)&&
           !memcmp(data+len,"-H\0",3)&&!data[n-1]&&!memchr(data+len+3,0,n-len-4)){
            char host[64];
            ok=config_get(17,host)&&!strcmp(data+len+3,host);
        }
#endif
        fclose(f);
    }else ok=0;
    if(ok)ok=syscall(SYS_pidfd_send_signal,fd,sig,NULL,0)==0;
#ifdef WNDR_MANAGED
    /* Release keeps udhcpc alive. For a profile change, wait for the
     * exact process we signalled. A zombie can still pass kill(pid,0). */
    if(ok&&sig==SIGTERM){
        struct pollfd child={fd,POLLIN,0};
        int r;
        do r=poll(&child,1,5000);while(r<0&&errno==EINTR);
        ok=r==1&&(child.revents&POLLIN);
    }
#endif
    close(fd);
    return ok;
#else
    (void)role;
    return 0;
#endif
}

static int dhcp_usr1(enum dhcp_role role){return dhcp_signal(role,SIGUSR1);}

/* Follow the shipped acos_service stop_dhcpd(). The daemon handles SIGUSR1 through its
 * event loop. Give it time to update the file before the existing R20 stop.
 * A stopped server has no PID. Never create or rewrite leases ourselves. */
static int lan_stop(void){
    const char *leases=STATE_ROOT "/tmp/udhcpd.leases";
    struct stat before,after;
    if(!stat(leases,&before)&&dhcp_usr1(LAN_SERVER)){
        int changed=0;
        for(int i=0;i<20;i++){
            usleep(50000);
            if(!stat(leases,&after)&&(before.st_mtim.tv_sec!=after.st_mtim.tv_sec||
                                      before.st_mtim.tv_nsec!=after.st_mtim.tv_nsec)){
                changed=1;
                break;
            }
        }
        if(!changed)fputs("LAN DHCP requested lease save, file update unconfirmed\n",stderr);
    }
    return run_fixed(LAN_SERVICE,"stop",NULL,8);
}
