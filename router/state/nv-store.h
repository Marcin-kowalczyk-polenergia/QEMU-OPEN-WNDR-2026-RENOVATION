/* SPDX-License-Identifier: MIT
 * Read a fixed set of up to twelve keys in one locked v8 snapshot.
 * Missing/deleted keys are empty. Return a presence mask or -1 on error.
 * Callers must resolve any nonempty factory defaults separately. */
#include <sys/file.h>
#ifndef STATE_ROOT
#define STATE_ROOT ""
#endif
#ifndef SERVER_UID
#define SERVER_UID 0
#endif
#ifndef NVRAM_DB
#define NVRAM_DB STATE_ROOT "/tmp/config/rehost-nvram-v8"
#endif
enum { NV_SLOTS=512, NV_KEY=128, NV_BANK=4100, NV_SLOT=132+2*NV_BANK,
       NV_SIZE=8+NV_SLOTS*NV_SLOT };
static int nv_read_exact(int fd, void *b, size_t n, off_t off) {
    unsigned char *p=b;
    while(n) {
        ssize_t r=pread(fd,p,n,off);
        if(r<0&&errno==EINTR)continue;
        if(r<=0)return -1;
        p+=r;n-=(size_t)r;off+=r;
    }
    return 0;
}
static int nv_open(const char *path,int private_file) {
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    struct stat s;
    if(fd<0)return -1;
    if(fstat(fd,&s)||!S_ISREG(s.st_mode)||s.st_uid!=SERVER_UID||
       (s.st_mode&(private_file?077:022))) {close(fd);return -1;}
    return fd;
}
static uint32_t nv_u32(const unsigned char *p){
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 |
           (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static int nv_read_lock(int fd){
    for(unsigned i=0;i<25;i++){
        if(!flock(fd,LOCK_SH|LOCK_NB))return 1;
        if(errno!=EINTR && errno!=EAGAIN && errno!=EWOULDBLOCK)return 0;
        usleep(10000);
    }
    return 0;
}
/* A stored deletion suppresses a factory value. Report it separately when
 * a caller needs to distinguish deletion from an explicitly empty value. */
/* A status display can report an unavailable key separately. Mutating
 * callers and other readers must reject an incomplete group. Broken
 * slot metadata and I/O failures always invalidate the entire snapshot. */
static int nv_scan(unsigned count,const char *const keys[],size_t width,
                       char values[][width],unsigned *deleted,unsigned *invalid){
    if(!count||count>12)return -1;
    unsigned seen=0,removed=0,bad=0;
    unsigned char header[8],key[132],bank[NV_BANK];
    memset(values,0,count*width);
    int fd=nv_open(NVRAM_DB,1);
    if(fd<0)return -1;
    struct stat s;
    if(!nv_read_lock(fd)||fstat(fd,&s)||s.st_size!=NV_SIZE||
       nv_read_exact(fd,header,sizeof header,0)||nv_u32(header)!=0x4e565238U||
       nv_u32(header+4)>NV_SLOTS)goto done;
    for(unsigned i=0;i<nv_u32(header+4);i++){
        off_t pos=8+(off_t)i*NV_SLOT;
        if(nv_read_exact(fd,key,sizeof key,pos)||!memchr(key,0,NV_KEY)||
           !key[0]||nv_u32(key+NV_KEY)>1)goto done;
        for(unsigned j=0;j<count;j++){
            if(strcmp((const char*)key,keys[j]))continue;
            if(seen&(1u<<j))goto invalid_field;
            seen|=1u<<j;
            if(nv_read_exact(fd,bank,sizeof bank,pos+132+nv_u32(key+NV_KEY)*NV_BANK))goto done;
            if(nv_u32(bank)>1||!memchr(bank+4,0,NV_BANK-4))goto invalid_field;
            if(nv_u32(bank))removed|=1u<<j;
            else {
                if(strlen((char*)bank+4)>=width)goto invalid_field;
                strcpy(values[j],(char*)bank+4);
            }
            continue;
invalid_field:
            if(!invalid)goto done;
            bad|=1u<<j;
        }
    }
    if(invalid)*invalid=bad;
    if(deleted)*deleted=removed;
    close(fd);return (int)seen;
done:
    close(fd);return -1;
}

static int nv_snapshot(unsigned count,const char *const keys[],size_t width,
                       char values[][width],unsigned *deleted){
    return nv_scan(count,keys,width,values,deleted,NULL);
}

static int nv_fields(unsigned count,const char *const keys[],size_t width,char values[][width]){
    return nv_snapshot(count,keys,width,values,NULL);
}
