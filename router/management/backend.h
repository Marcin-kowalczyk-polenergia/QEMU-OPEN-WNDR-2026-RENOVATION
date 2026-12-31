/* SPDX-License-Identifier: MIT
 * Local action framing and bounded worker replies. */
#define MAX_RESPONSE (2U*1024U*1024U)
static unsigned char body[MAX_RESPONSE+1];
#include "routes.h"
#include "workers.h"
#include "backup-size.h"
static int fullwrite(int fd,const void *p,size_t n) {
    const unsigned char *b=p;
    while(n) {ssize_t k=write(fd,b,n);if(k<0&&errno==EINTR)continue;if(k<=0)return -1;b+=k;n-=(size_t)k;}
    return 0;
}
static unsigned payload_length(unsigned route){
    static const unsigned size[]={0,0,0,0,0,1,3,61,0,192,9,0,32,150,5,91,91,0,BK_SIZE,BK_SIZE+32,0};
    return route>=128&&route<128+sizeof size/sizeof size[0]?size[route-128]:0;
}
static size_t read_worker(unsigned id,const unsigned char *data,unsigned char **payload){
    int action=id>=128&&id<149;
    if(!action&&id>=READERS)return 0;
    int fd=open_job(action?ACTION_JOB:id);
    if(fd<0)return 0;

    size_t off=0;
    struct timeval limit={110,0};
    if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit)||
       setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&limit,sizeof limit))goto done;
    if(action){
        unsigned n=payload_length(id);
        const char *op="ESCBRFLVGPDWHIATJKUXZ"+(id-128);
        if(fullwrite(fd,secret,64)||fullwrite(fd,op,1)||
           (n&&(!data||fullwrite(fd,data,n)))||shutdown(fd,SHUT_WR))goto done;
    }
    while(off<MAX_RESPONSE){
        ssize_t n=read(fd,body+off,MAX_RESPONSE-off);
        if(n<0&&errno==EINTR)continue;
        if(n<0){off=0;break;}
        if(!n)break;
        off+=(size_t)n;
    }
done:
    close(fd);
    if(!off||off==MAX_RESPONSE)return 0;
    *payload=body;
    return off;
}
