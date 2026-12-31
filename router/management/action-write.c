/* Real fixed router actions. Included by router-control.c only.
 * No writable path or executable derives from a request. */
#include "dhcp-paths.h"
#include <dirent.h>
#include <limits.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include "session.h"
#include "backup-size.h"
#define ACTION_BYTES (65u+BK_SIZE+32u)
static int action_valid(const char *b,size_t n){
    if(n!=65&&n!=66&&n!=68&&n!=126&&n!=257&&n!=74&&n!=97&&n!=215&&n!=156&&n!=70&&n!=65+BK_SIZE&&n!=ACTION_BYTES)return 0;
#ifdef WNDR_RELAY_SESSION_H
    if(!wndr_read_session())return 0;
#endif
    unsigned diff=0;for(size_t i=0;i<64;i++)diff|=(unsigned char)b[i]^(unsigned char)SESSION_TOKEN[i];
#ifdef WNDR_MANAGED
    if(!diff&&((n==65&&(b[64]=='K'||b[64]=='Z'))||
        (n==65+BK_SIZE&&b[64]=='U')||(n==ACTION_BYTES&&b[64]=='X')))return 1;
    if(!diff&&n==156&&(b[64]=='T'||b[64]=='J'))return 1;
    if(!diff&&n==70&&b[64]=='A'&&b[65]>=1&&b[65]<=2)return 1;
    if(!diff&&((n==65&&b[64]=='W')||(n==97&&b[64]=='H')||(n==215&&b[64]=='I')))return 1;
#endif
    return !diff&&((n==65&&strchr("ESCBRG",b[64])&&b[64])||(n==74&&b[64]=='D')||(n==126&&b[64]=='V')||(n==257&&b[64]=='P')||(n==66&&b[64]=='F'&&((unsigned char)b[65]&~0xbfu)==0)||(n==68&&b[64]=='L'&&(unsigned char)b[65]<=1&&(unsigned char)b[66]>=2&&(unsigned char)b[67]<=254&&(unsigned char)b[66]<=(unsigned char)b[67]));
}
/* Clear existing ring in place, under its producer's lock. Never create it. */
static int clear_log(void){
    int fd=open(AGLOG_STORE,O_RDWR|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return 0;
    struct stat st;unsigned char hdr[HEADER];int ok=0;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=SERVER_UID||st.st_nlink!=1||(st.st_mode&077)||st.st_size!=SIZE||flock(fd,LOCK_EX|LOCK_NB))goto done;
    if(pread(fd,hdr,sizeof hdr,0)!=(ssize_t)sizeof hdr||le32(hdr)!=0x41474c31u)goto done;
    uint32_t state=le32(hdr+4),count=state&511u,next=(state>>9)&255u;
    if((state>>17)||count>AGLOG_COUNT||(count<AGLOG_COUNT&&next!=count))goto done;
    /* Publish empty ring first, then erase old records. Retain magic/filter. */
    unsigned char zero[SIZE-HEADER]={0};
    if(pwrite(fd,zero,4,4)!=4||pwrite(fd,zero,sizeof zero,HEADER)!=(ssize_t)sizeof zero)goto done;
    ok=1;
done: close(fd);return ok;
}
static int nvram_commit_verified(void);
static int regular_root_exec(const char *p){
    struct stat s;
    return !stat(p,&s)&&S_ISREG(s.st_mode)&&s.st_uid==SERVER_UID&&!(s.st_mode&022)&&access(p,X_OK)==0;
}
static int run_fixed_status(const char *p,const char *arg,const char *arg2,unsigned seconds,int *code){
    if(code)*code=-1;
    if(!regular_root_exec(p)){fprintf(stderr,"fixed helper %s rejected (missing, owner, mode or execute permission)\n",p);return 0;}
    pid_t pid=fork();if(pid<0){fprintf(stderr,"fixed helper %s fork failed: errno=%d\n",p,errno);return 0;}
    if(!pid){
        int helper_log=!strcmp(p,"/rehost/lan-dhcp-service")||!strcmp(p,"/router/wan-profile");
        setpgid(0,0);
        sigset_t empty;sigemptyset(&empty);
        if(sigprocmask(SIG_SETMASK,&empty,NULL))_exit(126);
        if(chdir("/")!=0){if(helper_log)perror("original service helper chdir");_exit(126);}
        int fd=open("/dev/null",O_RDWR);
        if(fd<0||dup2(fd,0)<0)_exit(126);
        /* Keep service diagnostics off the panel response stream. */
        if(helper_log){
            if(dup2(STDERR_FILENO,STDOUT_FILENO)<0)_exit(126);
        }else if(dup2(fd,1)<0||dup2(fd,2)<0)_exit(126);
        if(fd>2)close(fd);
        char *const argv[]={(char*)p,(char*)arg,(char*)arg2,NULL};
        char *const env[]={"PATH=/rehost/bin:/bin:/sbin:/usr/bin:/usr/sbin","LD_LIBRARY_PATH=/usr/lib:/lib","LC_ALL=C",NULL};
        execve(p,argv,env);
        if(helper_log)perror("original service helper execve");
        _exit(127);
    }
    int status;
    for(unsigned i=0;i<seconds*10;i++){
        pid_t w=waitpid(pid,&status,WNOHANG);
        if(w==pid){
            if(code&&WIFEXITED(status))*code=WEXITSTATUS(status);
            int ok=WIFEXITED(status)&&WEXITSTATUS(status)==0;
            if(!ok)fprintf(stderr,"fixed helper %s exit=%d signal=%d\n",p,WIFEXITED(status)?WEXITSTATUS(status):-1,WIFSIGNALED(status)?WTERMSIG(status):0);
            return ok;
        }
        if(w<0&&errno!=EINTR){fprintf(stderr,"fixed helper %s wait failed: errno=%d\n",p,errno);return 0;}
        usleep(100000);
    }
    fprintf(stderr,"fixed helper %s timed out after %u seconds\n",p,seconds);
    kill(-pid,SIGKILL);kill(pid,SIGKILL);while(waitpid(pid,&status,0)<0&&errno==EINTR){}
    return 0;
}
static int run_fixed(const char *p,const char *arg,const char *arg2,unsigned seconds){
    return run_fixed_status(p,arg,arg2,seconds,NULL);
}
static int log_filter_set(unsigned requested){
    /* Exact original seven UI category bits, preserve all other bits.
       Commit the actual initialized store, not a local browser setting. */
    char v[64],set[96],oldset[96],*end;
    if(!config_get(0,v)||!v[0]||strspn(v,"0123456789")!=strlen(v))return 0;
    errno=0;unsigned long old=strtoul(v,&end,10);
    if(errno||*end||old>0xffffffffUL)return 0;
    unsigned long next=(old&~0xbfUL)|(requested&0xbfU);
    if(next==old)return 1;
    snprintf(set,sizeof set,"log_filter=%lu",next);
    snprintf(oldset,sizeof oldset,"log_filter=%lu",old);
    /* Match actual event producer: NVRAM is checked per event. The original
       ring stores its own legacy 16-bit filter; update under the same lock. */
    int fd=open(AGLOG_STORE,O_RDWR|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    struct stat st;unsigned char hdr[HEADER];int ok=0;
    if(fd<0)return 0;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=SERVER_UID||st.st_nlink!=1||(st.st_mode&077)||st.st_size!=SIZE||flock(fd,LOCK_EX|LOCK_NB))goto done;
    if(pread(fd,hdr,sizeof hdr,0)!=(ssize_t)sizeof hdr||le32(hdr)!=0x41474c31u)goto done;
    uint32_t ring_state=le32(hdr+4),count=ring_state&511u,next_slot=(ring_state>>9)&255u;
    if((ring_state>>17)||count>AGLOG_COUNT||(count<AGLOG_COUNT&&next_slot!=count))goto done;
    unsigned char mask[4]={(unsigned char)next,(unsigned char)(next>>8),0,0};
    if(!run_fixed(NVRAM_CLI,"set",set,4))goto rollback;
    if(!config_get(0,v)||!v[0]||strspn(v,"0123456789")!=strlen(v)||strtoul(v,&end,10)!=next||*end)goto rollback;
    if(pwrite(fd,mask,4,8)!=4)goto rollback;
    if(!nvram_commit_verified())goto rollback;
    ok=1;goto done;
rollback:
    (void)run_fixed(NVRAM_CLI,"set",oldset,4);
    if(pwrite(fd,hdr+8,4,8)!=4) fputs("log filter: journal rollback failed\n",stderr);
done:
    close(fd);return ok;
}
/* The 2014 nvram CLI drops nvram_commit()'s return value. R20 saves
 * to a temporary file and renames it. Require evidence of publication
 * in addition to the live readback done by each settings transaction. */
static int nvram_commit_verified(void){
    const char *path=STATE_ROOT "/persist/nvram.commit";
    struct stat old,now;
    int exists=!lstat(path,&old);
    if((!exists&&errno!=ENOENT)||(exists&&(!S_ISREG(old.st_mode)||
       old.st_uid!=SERVER_UID||old.st_nlink!=1||(old.st_mode&077))))return 0;
    if(!run_fixed(NVRAM_CLI,"commit",NULL,8))return 0;
    int fd=nv_open(path,1);
    if(fd<0)return 0;
    unsigned char header[16];
    int ok=!fstat(fd,&now)&&now.st_nlink==1&&
        (!exists||now.st_ino!=old.st_ino||now.st_dev!=old.st_dev)&&
        !nv_read_exact(fd,header,sizeof header,0)&&nv_u32(header)==0x4e565231U&&
        nv_u32(header+4)==1&&nv_u32(header+8)<=NV_SLOTS;
    close(fd);
    return ok;
}
/* Actual LAN service already exists in the rehost guest. Do not edit the
 * bridge address, WAN, original httpd, reservations, or lease file here. */
#define LAN_SERVICE "/rehost/lan-dhcp-service"
#include "dhcp-service.h"
static int pool_equal(const struct lan_pool *a,const struct lan_pool *b){
    return a->enabled==b->enabled&&a->first==b->first&&a->last==b->last;
}
static int pool_write(const struct lan_pool *p){
    char proto[32],first[40],last[40];
    snprintf(proto,sizeof proto,"lan_proto=%s",p->enabled?"dhcp":"static");
    char a1[16],a2[16];
    if(!lan_text(p->first,a1)||!lan_text(p->last,a2))return 0;
    snprintf(first,sizeof first,"dhcp_start=%s",a1);
    snprintf(last,sizeof last,"dhcp_end=%s",a2);
    /* All three restorations are attempted even if one fails. */
    int a=run_fixed(NVRAM_CLI,"set",proto,3);
    int b=run_fixed(NVRAM_CLI,"set",first,3);
    int c=run_fixed(NVRAM_CLI,"set",last,3);
    struct lan_pool actual;
    return a&&b&&c&&lan_pool_get(&actual)&&pool_equal(p,&actual);
}
/* Verify effective UDP service and actual config after the existing helper
 * reports success. The disabled case is confirmed by absence of DHCP port 67. */
static int pool_runtime_matches(const struct lan_pool *p){
    FILE *f=fopen("/proc/net/udp","r");if(!f)return 0;
    char line[256];unsigned port;
    int listening=0;
    while(fgets(line,sizeof line,f))
        if(sscanf(line,"%*u: %*8[0-9A-Fa-f]:%x",&port)==1&&port==67)listening=1;
    int ok=!ferror(f);fclose(f);
    if(!ok||listening!=(int)p->enabled)return 0;
    if(!p->enabled)return 1;
    f=fopen("/tmp/rehost-udhcpd.pid","r");if(!f)return 0;
    char *end;ok=fgets(line,sizeof line,f)!=NULL;fclose(f);
    if(!ok)return 0;
    errno=0;long pid=strtol(line,&end,10);
    if(errno||pid<=1||pid>INT_MAX||(*end!='\n'&&*end))return 0;
    char path[80];struct stat actual,expected;
    snprintf(path,sizeof path,"/proc/%ld/exe",pid);
    if(stat(path,&actual)||stat(DHCP_DIR "udhcpd",&expected)||
       actual.st_dev!=expected.st_dev||actual.st_ino!=expected.st_ino)return 0;
    f=fopen("/tmp/rehost-udhcpd.conf","r");if(!f)return 0;
    unsigned first=0,last=0;int bridge=0,capacity=0;
    while(fgets(line,sizeof line,f)){
        char key[24],v[64];
        if(sscanf(line,"%23s %63s",key,v)!=2)continue;
        if(!strcmp(key,"start")&&!lan_address(v,&first))first=0;
        if(!strcmp(key,"end")&&!lan_address(v,&last))last=0;
        if(!strcmp(key,"interface"))bridge=!strcmp(v,"br0");
        if(!strcmp(key,"max_leases")){
            /* Shared table for dynamic and reserved leases within the supported allocation range. */
            const char *want=lan_now.mask>=0xffffff00u?"253":lan_now.mask==0xfffffe00u?"509":"1024";
            capacity=!strcmp(v,want);
        }
    }
    ok=!ferror(f);fclose(f);
    return ok&&bridge&&capacity&&first==p->first&&last==p->last;
}
static int pool_apply(const struct lan_pool *next){
    struct lan_pool old;
    if(next->enabled>1||!lan_span(&lan_now,next->first,next->last)||
       !regular_root_exec(LAN_SERVICE)||!lan_pool_get(&old))return 0;
    if(pool_equal(&old,next)&&pool_runtime_matches(next))return 1;
    /* Existing service owns udhcpd lifecycle and verifies its UDP listener
       before successful start. Never ask the web supervisor to restart. */
    if(lan_stop()&&pool_write(next)&&run_fixed(LAN_SERVICE,"start",NULL,15)&&pool_runtime_matches(next)&&
       nvram_commit_verified()){
        struct lan_pool actual;
        if(lan_pool_get(&actual)&&pool_equal(next,&actual))return 1;
    }
    fputs("LAN DHCP Apply failed; restoring previous settings and service\n",stderr);
    int stopped=lan_stop();
    int restored=pool_write(&old);
    int started=stopped&&restored&&run_fixed(LAN_SERVICE,"start",NULL,15)&&pool_runtime_matches(&old);
    int committed=restored&&nvram_commit_verified();
    if(!stopped||!restored||!started||!committed)
        fputs("LAN DHCP rollback incomplete; inspect guest console before retrying\n",stderr);
    return 0;
}
#include "service-processes.h"
static int tor_processes(unsigned *mask){
    int ok=service_processes(mask);
    *mask&=PROC_TOR_GROUP;
    return ok;
}
#include "tor-listeners.h"
#include "tor-status.h"
static unsigned seen_procs,seen_ports;
static const char *tor_result;
static int tor_observe(unsigned *procs,unsigned *ports){
    *procs=0;*ports=0;
    if(!lan_now.ip&&!lan_live())return 0;
    int process_ok=tor_processes(procs),port_ok=tor_listeners(ports);
    seen_procs=*procs;seen_ports=*ports;
    return process_ok&&port_ok;
}
static int tor_action(int enable){
    unsigned procs,ports;
    /* The action lock serializes changes. Only PID 1 signals its children. */
    tor_result="observation";
    int observed=tor_observe(&procs,&ports);
    if(enable){
        if(!observed)return 0;
        tor_result="partial";
        if(proxy_conflict||!access(PROXY_FAILED,F_OK)||!access("/router/stopping",F_OK))return 0;
        if(access(PROXY_REQUEST,F_OK)){
            if(errno!=ENOENT||procs||ports||!access(PROXY_ACTIVE,F_OK))return 0;
            int fd=open(PROXY_REQUEST,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
            if(fd<0)return 0;
            close(fd);
        }
    }else{
        if(unlink(PROXY_REQUEST)&&errno!=ENOENT)return 0;
        if(unlink(PROXY_FAILED)&&errno!=ENOENT)return 0;
    }
    for(unsigned i=0;i<=48;i++){
        observed=tor_observe(&procs,&ports);
        tor_result=observed?"timeout":"observation";
        if(enable&&!access(PROXY_FAILED,F_OK)){tor_result="failed";return 0;}
        if(observed&&!proxy_conflict){
            int up=proxy_local(procs,ports)&&!access(PROXY_ACTIVE,F_OK);
            int down=!procs&&!ports&&access(PROXY_ACTIVE,F_OK)&&errno==ENOENT;
            if(enable?up:down){tor_result="confirmed";return 1;}
        }
        if(i<48)usleep(250000);
    }
    /* Leave unexpected listeners alone, even on an explicit stop. */
    return 0;
}
static int reboot_environment(void){
    char marker[80],cmd[200];FILE *f=fopen("/persist/wndr4500-nvram-r14","r");
    if(!f)return 0;
    int ok=fgets(marker,sizeof marker,f)&&(!strcmp(marker,"WNDR4500-NVRAM-R14\n")||!strcmp(marker,"WNDR4500-NVRAM-R14"));fclose(f);
    if(!ok||!regular_root_exec("/rehost/platform")||!regular_root_exec("/bin/busybox"))return 0;
    f=fopen("/proc/1/cmdline","r");if(!f)return 0;
    size_t n=fread(cmd,1,sizeof cmd-1,f);fclose(f);cmd[n]=0;
    return n&&(!strcmp(cmd,"/init")||(!strcmp(cmd,"/bin/sh")&&n>8&&!strcmp(cmd+8,"/init")));
}
static int request_reboot(void){
    if(!reboot_environment())return 0;
    /* The archived BusyBox reboot applet sends this exact signal to PID1.
       The existing init performs shutdown, unmount and actual reboot. */
    return kill(1,SIGTERM)==0;
}
static int action_execute(char op,unsigned value){
    (void)value;
    if(op=='C')return clear_log();
    if(op=='F')return log_filter_set(value);
    if(op=='E'||op=='S')return tor_action(op=='E');
    if(op=='B')return request_reboot();
    if(op=='R')return dhcp_usr1(WAN_CLIENT);
    if(op=='L'){struct lan_pool next={value>>16,(lan_now.ip&~255u)|((value>>8)&255u),(lan_now.ip&~255u)|(value&255u)};return pool_apply(&next);}
    return 0;
}
