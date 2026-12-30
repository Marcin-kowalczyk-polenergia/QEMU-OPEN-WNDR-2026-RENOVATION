/* SPDX-License-Identifier: MIT
 * Fixed guest Boa requests, carried over from the 3p.1 transport. */
#define MAX_RESPONSE (2U*1024U*1024U)
static unsigned char body[MAX_RESPONSE+1];
#include "routes.h"
#include "backup-size.h"
static int fullwrite(int fd,const void *p,size_t n) {
    const unsigned char *b=p;
    while(n) {ssize_t k=write(fd,b,n);if(k<0&&errno==EINTR)continue;if(k<=0)return -1;b+=k;n-=(size_t)k;}
    return 0;
}
static int dial(const char *ip,unsigned port,int timeout) {
    struct sockaddr_in a; struct timeval tv={timeout,0};
    int fd=socket(AF_INET,SOCK_STREAM,0);if(fd<0)return -1;
    if(timeout&&(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv)<0||setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv)<0)){close(fd);return -1;}
    memset(&a,0,sizeof a);a.sin_family=AF_INET;a.sin_port=htons((uint16_t)port);
    if(inet_pton(AF_INET,ip,&a.sin_addr)!=1||connect(fd,(struct sockaddr *)&a,sizeof a)<0){close(fd);return -1;}
    return fd;
}
static unsigned payload_length(unsigned route){
    static const unsigned size[]={0,0,0,0,0,1,3,61,0,192,9,0,32,150,5,91,91,0,BK_SIZE,BK_SIZE+32,0};
    return route>=128&&route<128+sizeof size/sizeof size[0]?size[route-128]:0;
}
static size_t fetch(unsigned route,const unsigned char *value) {
    int write_action=route>=128&&route<149;
    if(!write_action&&route>=sizeof paths/sizeof paths[0])return 0;
    int fd=dial("127.0.0.1",BOA_PORT,110);if(fd<0)return 0;
    char req[BK_SIZE+640];int n;
    if(write_action)n=snprintf(req,sizeof req,"POST /cgi-bin/action.cgi HTTP/1.0\r\nHost: 127.0.0.1:%u\r\nContent-Type: application/octet-stream\r\nContent-Length: %u\r\nConnection: close\r\n\r\n%s%c",(unsigned)BOA_PORT,65u+payload_length(route),SESSION_TOKEN,"ESCBRFLVGPDWHIATJKUXZ"[route-128]);
    else n=snprintf(req,sizeof req,"GET %s HTTP/1.0\r\nHost: 127.0.0.1:%u\r\nConnection: close\r\n\r\n",paths[route],(unsigned)BOA_PORT);
    unsigned count=payload_length(route);
    if(count&&(n<=0||!value||(size_t)n+count>=sizeof req)){close(fd);return 0;}
    if(count){memcpy(req+n,value,count);n+=(int)count;}
    if(n<=0||(size_t)n>=sizeof req||fullwrite(fd,req,(size_t)n)<0){close(fd);return 0;}
    size_t off=0;
    while(off<MAX_RESPONSE) {
        ssize_t k=read(fd,body+off,MAX_RESPONSE-off);
        if(k<0&&errno==EINTR)continue;
        if(k<0){off=0;break;} if(!k)break;off+=(size_t)k;
    }
    close(fd);
    return off==MAX_RESPONSE?0:off;
}
