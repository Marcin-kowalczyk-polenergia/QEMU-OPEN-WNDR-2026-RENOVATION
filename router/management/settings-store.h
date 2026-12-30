/* Fixed private files for the router state disk. The browser has no route
   for fetching the password verifier. Only the in-guest management service
   can read it. Replacement requires the exact previous record. */
#ifndef STATE_ROOT
#define STATE_ROOT ""
#endif
#define DISK STATE_ROOT "/persist"
#define ADMIN_FILE DISK "/.wndr-boa-admin-v1"
#define ADMIN_SIZE 96
#define STORE_LIMIT 24576
static int saved_read(const char *path,void *buf,size_t cap,size_t *len,int priv){
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    struct stat st;*len=0;
    if(fd<0)return errno==ENOENT?0:-1;
    int ok=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_nlink==1&&
        (priv<0||(st.st_uid==SERVER_UID&&!(st.st_mode&(priv?077:022))))&&st.st_size>=0&&(uint64_t)st.st_size<=cap;
    while(ok&&*len<(size_t)st.st_size){
        ssize_t n=read(fd,(char*)buf+*len,(size_t)st.st_size-*len);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){ok=0;break;}
        *len+=(size_t)n;
    }
    char c;
    if(ok&&read(fd,&c,1)!=0)ok=0;
    close(fd);return ok?1:-1;
}
/* mkfs.ext4 -d copies the host creator UID onto the non-secret marker. */
static int disk_ok(void){
    struct stat st;char data[64];size_t n;
    return !lstat(DISK,&st)&&S_ISDIR(st.st_mode)&&st.st_uid==SERVER_UID&&!(st.st_mode&022)&&
        saved_read(DISK "/wndr4500-nvram-r14",data,sizeof data,&n,-1)==1&&
        n==sizeof("WNDR4500-NVRAM-R14\n")-1&&!memcmp(data,"WNDR4500-NVRAM-R14\n",n);
}
static int atomic_file(const char *dir,const char *path,const void *data,size_t len,mode_t mode){
    char tmp[1024],verify[STORE_LIMIT];size_t n,off=0;
    int k=snprintf(tmp,sizeof tmp,"%s.XXXXXX",path);
    if(k<1||(size_t)k>=sizeof tmp||len>sizeof verify)return 0;
    int d=open(dir,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_DIRECTORY);
    if(d<0)return 0;
    int fd=mkstemp(tmp);
    if(fd<0){close(d);return 0;}
    while(off<len){
        ssize_t w=write(fd,(const char*)data+off,len-off);
        if(w<0&&errno==EINTR)continue;
        if(w<=0)break;
        off+=(size_t)w;
    }
    int ok=off==len&&!fchmod(fd,mode)&&!fsync(fd);
    if(close(fd))ok=0;
    if(ok&&!rename(tmp,path)){
        ok=!fsync(d)&&saved_read(path,verify,sizeof verify,&n,mode==0600)==1&&n==len&&!memcmp(data,verify,n);
    }else{unlink(tmp);ok=0;}
    close(d);return ok;
}
static int saved_write(const char *dir,const char *path,const void *data,size_t len){
    return atomic_file(dir,path,data,len,0600);
}
static int is_verifier(const char *v){
    for(size_t i=0;i<ADMIN_SIZE;i++)
        if(!((v[i]>='a'&&v[i]<='f')||(v[i]>='0'&&v[i]<='9')))return 0;
    return 1;
}
static int admin_read(char out[ADMIN_SIZE+1]){
    size_t n;out[0]=0;
    if(!disk_ok())return 0;
    int rc=saved_read(ADMIN_FILE,out,ADMIN_SIZE,&n,1);
    if(!rc)return 1; /* factory state only on a valid disk with no record */
    if(rc<0||n!=ADMIN_SIZE||!is_verifier(out))return 0;
    out[n]=0;return 1;
}
static int admin_change(const char *data){
    char old[ADMIN_SIZE+1]={0};
    if(!admin_read(old)||memcmp(data,old,ADMIN_SIZE)||!is_verifier(data+ADMIN_SIZE))return 0;
    return saved_write(DISK,ADMIN_FILE,data+ADMIN_SIZE,ADMIN_SIZE);
}
