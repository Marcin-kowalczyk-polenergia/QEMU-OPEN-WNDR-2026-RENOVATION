/* SPDX-License-Identifier: MIT
 * One observation path for the dashboard and the original Tor controls.
 * Only these bits escape the scanner. Ignore zombies and vanished tasks.
 */
#ifndef WNDR_SERVICE_PROCESSES_H
#define WNDR_SERVICE_PROCESSES_H
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef STATE_ROOT
#define STATE_ROOT ""
#endif
enum { PROC_TOR=1, PROC_POLIPO=2, PROC_MONITOR=4, PROC_RESPAWN=8,
       PROC_LAN=16, PROC_WAN=32, PROC_TOR_GROUP=15 };

static int proc_disappeared(DIR *d,const char *name,int err){
    struct stat st;
    return (err==ENOENT||err==ESRCH)&&fstatat(dirfd(d),name,&st,AT_SYMLINK_NOFOLLOW)<0&&
           (errno==ENOENT||errno==ESRCH);
}
static unsigned service_bit(const char *name){
    if(!strcmp(name,"tor"))return PROC_TOR;
    if(!strcmp(name,"polipo"))return PROC_POLIPO;
    if(!strcmp(name,"tor-monitor"))return PROC_MONITOR;
    if(!strcmp(name,"tor-respawn"))return PROC_RESPAWN;
    if(!strcmp(name,"udhcpd"))return PROC_LAN;
    if(!strcmp(name,"udhcpc"))return PROC_WAN;
    return 0;
}
static int service_processes(unsigned *mask){
    *mask=0;
    DIR *d=opendir(STATE_ROOT "/proc");
    if(!d)return 0;
    int ok=1,init_seen=0;
    unsigned count=0;
    for(;;){
        errno=0;
        struct dirent *entry=readdir(d);
        if(!entry){if(errno)ok=0;break;}
        const char *name=entry->d_name;
        size_t len=strlen(name);
        if(!len||strspn(name,"0123456789")!=len)continue;
        if(++count>4096){ok=0;break;}
        if(len>12){ok=0;continue;}
        char path[24],line[2048];
        snprintf(path,sizeof path,"%.12s/stat",name);
        int fd=openat(dirfd(d),path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        ssize_t n=-1;
        if(fd>=0){
            do{n=read(fd,line,sizeof line-1);}while(n<0&&errno==EINTR);
        }
        int err=errno;
        if(fd>=0)close(fd);
        if(n<0&&proc_disappeared(d,name,err))continue;
        if(n<=0||n==(ssize_t)sizeof line-1||line[n-1]!='\n'||memchr(line,0,(size_t)n)){
            ok=0;continue;
        }
        line[n]=0;
        char *left=strchr(line,'('),*right=strrchr(line,')');
        if(!left||!right||left>=right||right[1]!=' '||!right[2]||right[3]!=' '){
            ok=0;continue;
        }
        if(right[2]=='Z'||right[2]=='X'||right[2]=='x')continue;
        if(!strcmp(name,"1"))init_seen=1;
        *right=0;
        unsigned bit=service_bit(left+1);
        if(bit&*mask&(PROC_TOR|PROC_POLIPO|PROC_MONITOR))ok=0;
        *mask|=bit;
    }
    closedir(d);
    return ok&&init_seen;
}
#endif
