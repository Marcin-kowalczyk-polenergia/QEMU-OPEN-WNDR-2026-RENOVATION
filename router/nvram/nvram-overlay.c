/* Shared NVRAM adapter. The working store is RAM; only commit
 * publishes a validated snapshot on the dedicated guest state filesystem.
 * Original ACOS wrappers and ABI are unchanged. */
#define API __attribute__((visibility("default")))
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
#ifdef __mips__
/* Linux MIPS o32 flags; use historical uClibc symbols, no host sysroot. */
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_TRUNC 0x200
#define O_DIRECTORY 0x10000
#define O_CREAT 0x100
#define O_NOFOLLOW 0x20000
#define O_CLOEXEC 0x80000
#define LOCK_EX 2
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define SEEK_END 2
extern int open(const char*,int,...), close(int), flock(int,int), ftruncate(int,long);
extern long lseek(int,long,int);
extern void *mmap(void*,unsigned long,int,int,int,long);
extern int munmap(void*,unsigned long), *__errno_location(void);
extern long write(int,const void*,unsigned long), read(int,void*,unsigned long);
extern int fsync(int), rename(const char*,const char*), unlink(const char*);
extern char *getenv(const char*);
#define ERRNO (*__errno_location())
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#define ERRNO errno
#endif
#ifndef DB_PATH
#define DB_PATH "/tmp/config/rehost-nvram-v8"
#endif
#ifndef STATE_DIR
#define STATE_DIR "/persist"
#endif
#define STATE_PATH STATE_DIR "/nvram.commit"
#define STATE_TEMP STATE_DIR "/nvram.tmp"
#define STATE_MARKER STATE_DIR "/wndr4500-nvram-r14"
#define STATE_MAGIC 0x4e565231U
#define STATE_VERSION 1U
#include "defaults.inc"
#define MAGIC 0x4e565238U
#define SLOTS 512U
/* A slot publishes a replacement via a single aligned word. If a process
 * dies copying a value, the previously published bank remains intact. */
struct value { unsigned deleted; char val[4096]; };
struct change { char key[128]; unsigned active; struct value bank[2]; };
struct db { unsigned magic, count; struct change changes[SLOTS]; };
struct txn { int fd; struct db *d; };
static char cache[SLOTS][4096];
static unsigned len(const char *s){unsigned i=0;while(s[i])++i;return i;}
static int eq(const char *a,const char *b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static void copy(char *a,const char *b){while((*a++=*b++)){}}
static void barrier(void){__sync_synchronize();}
static int find(struct db *d,const char *key){
    for(unsigned i=0;i<d->count;++i)if(eq(key,d->changes[i].key))return (int)i;
    return -1;
}
static int put(struct db *d,const char *key,const char *val){
    if(!key||!*key||len(key)>=sizeof(d->changes[0].key)||(val&&len(val)>=sizeof(d->changes[0].bank[0].val)))return -22;
    int i=find(d,key);unsigned fresh=i<0;
    if(fresh){if(d->count==SLOTS)return -12;i=(int)d->count;}
    struct change *c=&d->changes[i];
    unsigned next=fresh?0:1-c->active;
    if(fresh)copy(c->key,key);
    c->bank[next].deleted=!val;
    if(val)copy(c->bank[next].val,val);else c->bank[next].val[0]=0;
    barrier();c->active=next;barrier();
    if(fresh)d->count++;
    if(val)copy(cache[i],val);else cache[i][0]=0;
    return 0;
}
static void seed(struct db *d){
    const char *v;
    d->magic=0;barrier();d->count=0;
    v=getenv("REHOST_CONFIGURED");if(v&&eq(v,"1"))put(d,"blank_state","0");
    v=getenv("REHOST_LAN_IFNAME");if(v)put(d,"lan_ifname",v);
    v=getenv("REHOST_LAN_IFNAMES");if(v)put(d,"lan_ifnames",v);
    v=getenv("REHOST_WAN_IFNAME");if(v){put(d,"wan_ifname",v);put(d,"wan_ifnames",v);}
    /* Caller publishes MAGIC only after successful initialization. */
}
/* Snapshot format: 4 little-endian u32 words (magic, version, record
 * count, FNV-1a checksum), then count records with 3 u32 lengths/flags
 * (key bytes, value bytes, deleted), followed by un-NUL-terminated bytes.
 * Only active banks are stored; unused/old password bytes are not copied.
 * Checksum detects accidental corruption, not malicious tampering. */
struct state_header { unsigned magic, version, count, checksum; };
struct state_record { unsigned keylen, vallen, deleted; };
static unsigned hash_bytes(unsigned h,const void *buf,unsigned n){
    const unsigned char *p=buf;while(n--){h^=*p++;h*=16777619U;}return h;
}
static int read_exact(int fd,void *buf,unsigned n){
    char *p=buf;while(n){long r=read(fd,p,n);if(r<0&&ERRNO==4)continue;
        if(r<=0)return -1;p+=r;n-=(unsigned)r;}return 0;
}
static int write_exact(int fd,const void *buf,unsigned n){
    const char *p=buf;while(n){long r=write(fd,p,n);if(r<0&&ERRNO==4)continue;
        if(r<=0)return -1;p+=r;n-=(unsigned)r;}return 0;
}
static int at_eof(int fd){
    char c;long r;do{r=read(fd,&c,1);}while(r<0&&ERRNO==4);return r==0;
}
static int valid_state_dir(void){
    static const char marker[]="WNDR4500-NVRAM-R14\n";
    char b[sizeof(marker)];
    int fd=open(STATE_MARKER,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return 0;
    int ok=!read_exact(fd,b,sizeof(marker)-1)&&at_eof(fd);
    close(fd);b[sizeof(marker)-1]=0;return ok&&eq(b,marker);
}
static int always_runtime(const char *k){
    static const char *const keys[]={
        "wan_lease","dhcp_serv_ip","gui_Internet_state",
        "gui_AttachedDevices_num","gui_Wireless_Radio_state",
        "gui_Wireless_Security_state","gui_GuestNetwork_enable",
        "gui_GuestNetwork_sec_profile"
    };
    for(unsigned i=0;i<COUNT(keys);++i)if(eq(k,keys[i]))return 1;
    return 0;
}
static int lease_field(const char *k){
    return eq(k,"wan_ipaddr")||eq(k,"wan_netmask")||eq(k,"wan_gateway")||eq(k,"wan_dns");
}
static const char *lookup(struct db *,const char *,int);
static int dhcp_mode(struct db *d){
    const char *v=lookup(d,"wan_proto",0);return v&&eq(v,"dhcp");
}
static int reset_runtime(struct db *d){
    if(put(d,"wan_lease","0")||put(d,"dhcp_serv_ip","")||
       put(d,"gui_Internet_state","0")||put(d,"gui_AttachedDevices_num","0"))return -1;
    if(dhcp_mode(d)){
        if(put(d,"wan_ipaddr","0.0.0.0")||put(d,"wan_netmask","0.0.0.0")||
           put(d,"wan_gateway","0.0.0.0")||put(d,"wan_dns",""))return -1;
    }
    return 0;
}
static int restore(struct db *d){
    if(!valid_state_dir())return -1;
    int fd=open(STATE_PATH,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return ERRNO==2?reset_runtime(d):-1;
    struct state_header h;
    int rc=-1;
    if(read_exact(fd,&h,sizeof(h))||h.magic!=STATE_MAGIC||
       h.version!=STATE_VERSION||h.count>SLOTS)goto done;
    unsigned checksum=hash_bytes(2166136261U,&h.count,sizeof(h.count));
    for(unsigned i=0;i<h.count;++i){
        struct state_record r;char key[128],val[4096];
        if(read_exact(fd,&r,sizeof(r))||!r.keylen||r.keylen>=sizeof(key)||
           r.vallen>=sizeof(val)||r.deleted>1||(r.deleted&&r.vallen))goto done;
        if(read_exact(fd,key,r.keylen)||read_exact(fd,val,r.vallen))goto done;
        key[r.keylen]=0;val[r.vallen]=0;
        if(len(key)!=r.keylen||len(val)!=r.vallen||always_runtime(key))goto done;
        checksum=hash_bytes(checksum,&r,sizeof(r));
        checksum=hash_bytes(checksum,key,r.keylen);
        checksum=hash_bytes(checksum,val,r.vallen);
        if(put(d,key,r.deleted?0:val))goto done;
    }
    if(!at_eof(fd)||checksum!=h.checksum)goto done;
    rc=reset_runtime(d);
done:
    close(fd);return rc;
}
static int keep_record(struct change *c,int dhcp){
    return !always_runtime(c->key)&&!(dhcp&&lease_field(c->key));
}
static struct state_record record_for(struct change *c){
    struct value *v=&c->bank[c->active];
    struct state_record r={len(c->key),v->deleted?0:len(v->val),v->deleted};
    return r;
}
static int save(struct db *d){
    if(!valid_state_dir())return -1;
    int dir=open(STATE_DIR,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(dir<0)return -1;
    int dhcp=dhcp_mode(d),rc=-1,fd=-1;
    struct state_header h={STATE_MAGIC,STATE_VERSION,0,0};
    for(unsigned i=0;i<d->count;++i)if(keep_record(&d->changes[i],dhcp))++h.count;
    h.checksum=hash_bytes(2166136261U,&h.count,sizeof(h.count));
    for(unsigned i=0;i<d->count;++i){
        struct change *c=&d->changes[i];if(!keep_record(c,dhcp))continue;
        struct state_record r=record_for(c);
        h.checksum=hash_bytes(h.checksum,&r,sizeof(r));
        h.checksum=hash_bytes(h.checksum,c->key,r.keylen);
        h.checksum=hash_bytes(h.checksum,c->bank[c->active].val,r.vallen);
    }
    fd=open(STATE_TEMP,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)goto done;
    if(write_exact(fd,&h,sizeof(h)))goto done;
    for(unsigned i=0;i<d->count;++i){
        struct change *c=&d->changes[i];if(!keep_record(c,dhcp))continue;
        struct state_record r=record_for(c);
        if(write_exact(fd,&r,sizeof(r))||write_exact(fd,c->key,r.keylen)||
           write_exact(fd,c->bank[c->active].val,r.vallen))goto done;
    }
    if(fsync(fd)<0)goto done;
    if(close(fd)<0){fd=-1;goto done;}fd=-1;
    if(rename(STATE_TEMP,STATE_PATH)<0||fsync(dir)<0)goto done;
    rc=0;
done:
    if(fd>=0)close(fd);
    if(rc)unlink(STATE_TEMP);
    close(dir);return rc;
}
static int begin(struct txn *t){
    t->d=0;t->fd=open(DB_PATH,O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
    if(t->fd<0)return -1;
    while(flock(t->fd,LOCK_EX)<0){if(ERRNO!=4)goto bad;}
    long n=lseek(t->fd,0,SEEK_END);
    if(n==0){if(ftruncate(t->fd,(long)sizeof(struct db))<0)goto bad;}
    else if(n!=(long)sizeof(struct db))goto bad;
    t->d=mmap(0,sizeof(struct db),PROT_READ|PROT_WRITE,MAP_SHARED,t->fd,0);
    if(t->d==(void*)-1){t->d=0;goto bad;}
    if(t->d->magic==0){
        seed(t->d);
        if(restore(t->d))goto bad;
        barrier();t->d->magic=MAGIC;
    }
    if(t->d->magic!=MAGIC||t->d->count>SLOTS)goto bad;
    return 0;
bad:
    if(t->d)munmap(t->d,sizeof(struct db));
    close(t->fd);
    return -1;
}
static void end(struct txn *t){munmap(t->d,sizeof(struct db));close(t->fd);}
static const char *lookup(struct db *d,const char *key,int snapshot){
    int i=find(d,key);
    if(i>=0){
        struct change *c=&d->changes[i];
        struct value *v=&c->bank[c->active];
        if(v->deleted)return 0;
        if(!snapshot)return v->val;
        copy(cache[i],v->val);return cache[i];
    }
    for(unsigned j=0;j<COUNT(factory);++j)if(eq(key,factory[j].key))return factory[j].missing?0:factory[j].val;
    return 0;
}
API char *nvram_get(const char *key){
    struct txn t;if(!key||begin(&t))return 0;
    const char *v=lookup(t.d,key,1);end(&t);
    return (char *)v;
}
API int nvram_set(const char *key,const char *val){struct txn t;if(begin(&t))return -5;int rc=put(t.d,key,val);end(&t);return rc;}
API int nvram_unset(const char *key){return nvram_set(key,0);}
API int nvram_init(void *unused){(void)unused;struct txn t;if(begin(&t))return -5;end(&t);return 0;}
API int nvram_commit(void){struct txn t;if(begin(&t))return -5;int rc=save(t.d);end(&t);return rc?-5:0;}
API int nvram_loaddefault(void){struct txn t;if(begin(&t))return -5;seed(t.d);if(reset_runtime(t.d)){end(&t);return -5;}barrier();t.d->magic=MAGIC;end(&t);return 0;}
static int emit(char *buf,unsigned cap,unsigned *pos,const char *key,const char *val){
    if(!val)return 0;unsigned a=len(key),b=len(val);if(a+b+3>cap-*pos)return -28;
    for(unsigned i=0;i<a;++i)buf[(*pos)++]=key[i];buf[(*pos)++]='=';
    for(unsigned i=0;i<b;++i)buf[(*pos)++]=val[i];buf[(*pos)++]=0;buf[*pos]=0;return 0;
}
API int nvram_getall(char *buf,int cap){
    struct txn t;if(!buf||cap<2)return -22;if(begin(&t))return -5;
    unsigned pos=0;int rc=0;buf[0]=buf[1]=0;
    for(unsigned i=0;i<COUNT(factory);++i){
        unsigned j=0;for(;j<i;++j)if(eq(factory[i].key,factory[j].key))break;if(j<i)continue;
        rc=emit(buf,(unsigned)cap,&pos,factory[i].key,lookup(t.d,factory[i].key,0));if(rc)goto done;
    }
    for(unsigned i=0;i<t.d->count;++i){
        const char *k=t.d->changes[i].key;
        unsigned j=0;for(;j<COUNT(factory);++j)if(eq(k,factory[j].key))break;if(j<COUNT(factory))continue;
        rc=emit(buf,(unsigned)cap,&pos,k,lookup(t.d,k,0));if(rc)goto done;
    }
done:end(&t);return rc;
}
