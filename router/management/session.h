/* SPDX-License-Identifier: MIT
 * The LAN service creates an internal action key in guest RAM at startup.
 * No token, state disk or per-launch key is a compiler input. */
#ifndef WNDR_RELAY_SESSION_H
#define WNDR_RELAY_SESSION_H
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef WNDR_SESSION_FILE
#define WNDR_SESSION_FILE "/router/relay.token"
#endif
#ifndef WNDR_SESSION_OWNER
#define WNDR_SESSION_OWNER 0
#endif
static char wndr_relay_key[65];
#define SESSION_TOKEN wndr_relay_key
static int wndr_read_session(void){
    struct stat s;
    int fd=open(WNDR_SESSION_FILE,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return 0;
    int ok=!fstat(fd,&s)&&S_ISREG(s.st_mode)&&s.st_uid==WNDR_SESSION_OWNER&&
        s.st_nlink==1&&(s.st_mode&07777)==0400&&s.st_size==64;
    size_t off=0;
    while(ok&&off<sizeof wndr_relay_key){
        ssize_t n=read(fd,wndr_relay_key+off,sizeof wndr_relay_key-off);
        if(n<0&&errno==EINTR)continue;
        if(n<0)ok=0;
        if(n<=0)break;
        off+=(size_t)n;
    }
    close(fd);
    if(!ok||off!=64)return 0;
    wndr_relay_key[64]=0;
    for(size_t i=0;i<64;i++){
        unsigned char c=(unsigned char)wndr_relay_key[i];
        if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return 0;
    }
    return 1;
}
#endif
