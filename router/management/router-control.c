/* SPDX-License-Identifier: MIT
 * 2014-mode direct CGI worker. Root Boa needs no privilege broker/socket.
 * Web actions require the internal key. A separate local entry checks
 * the foreground root UART. Both use the same locked transactions.
 */
#define _GNU_SOURCE
#include "lan-plan.h"
#include <stdlib.h>
#include <signal.h>
#include "aglog-read.c"
#include "components/broadcom/date.h"
#define LIMIT 65536
#define SERVER_UID 0
#include "dhcp-read.c"
#include "config-read.c"
#include "action-write.c"
#include "settings-store.h"
#include "reservations.h"
#ifdef WNDR_NETWORK
#include "network-install.h"
#include "lan-service.h"
#include "dns-write.h"
#ifdef WNDR_MANAGED
#include "managed.h"
#include "static-row.h"
#include "static-kernel.h"
#include "static-routes.h"
#include "forward.h"
#include "renumber.h"
#include "managed-events.h"
#endif
#endif

static void headers(int ok) {
    if(!ok)puts("Status: 503 Service Unavailable");
    puts("Content-Type: application/json\nCache-Control: no-store\nX-Content-Type-Options: nosniff\n");
}
static int unavailable(void){headers(0);puts("{\"schema\":1,\"error\":\"Metadata unavailable\"}");return 0;}
static int emit_read(char op,int cgi) {
    char *buf=NULL;size_t len=0;FILE *out=open_memstream(&buf,&len);int ok=0;
    if(out){
        int rc=op=='J'?!pf_do(PF_JSON,NULL,out):op=='T'?sr_json(out):op=='L'?journal_read(out):op=='D'?dhcp_read(out):config_read(out);
        int cl=fclose(out);ok=rc==0&&cl==0&&len>0&&len<=LIMIT;
    }
    if(!ok){free(buf);return cgi?unavailable():1;}
    if(cgi)headers(1);
    if(op!='L'){fwrite(buf,1,len,stdout);putchar('\n');}
    else{
        fputs("{\"schema\":1,",stdout);
        bcm_journal_time();
        fputs(",\"text\":\"",stdout);
        for(size_t i=0;i<len;i++){
            unsigned char c=buf[i];
            if(c=='"'||c=='\\')printf("\\%c",c);
            else if(c=='\n')fputs("\\n",stdout);
            else if(c>=32&&c<127)putchar(c);else putchar('?');
        }
        puts("\"}");
    }
    free(buf);return cgi?0:!!ferror(stdout);
}
static int direct_read(char op){return emit_read(op,1);}
static int action_lock(const char *lockpath){
    int fd=open(lockpath,O_RDWR|O_CREAT|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC,0600);
    if(fd<0)return -1;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid!=SERVER_UID||st.st_nlink!=1||
       (st.st_mode&07777)!=0600||flock(fd,LOCK_EX|LOCK_NB)){close(fd);return -1;}
    return fd;
}
#ifdef WNDR_MANAGED
/* Local lifecycle operations only. No relay or HTTP route selects them. */
static int wan_lifecycle(const char *op){
    int fd=action_lock(STATE_ROOT "/router/action.lock");
    if(fd<0)return 1;
    int ok=1;
    if(!strcmp(op,"wan-check")){
        /* PID 1 saw an expiry with no live client. Recheck under the
         * Apply lock before disabling forwarding. Never signal a stale PID. */
        if(nv_expiry()>0&&!dhcp_signal(WAN_CLIENT,0)){
            FILE *f=fopen(STATE_ROOT "/proc/sys/net/ipv4/ip_forward","w");
            if(f){fputs("0\n",f);fclose(f);}
            /* Client loss has no deconfig callback. Withdraw active
             * mappings here too, retaining the operator's saved list. */
            if(pf_do(PF_DOWNLINK,NULL,NULL))failed("client_missing");
            ok=0;
        }
    }else ok=profile_command(!strcmp(op,"wan-boot")?"boot":"stop");
    if(!ok)fprintf(stderr,"WNDR: %s failed at %s\n",op,failed_at);
    close(fd);
    return ok?0:1;
}
#endif
#include "backup.h"
/* Typed commands only. Each caller authenticates its own transport first.
 * Payload widths are checked again here, with the shared action lock held. */
static int apply_locked(char op,const unsigned char *d,size_t size,int *restarting){
    *restarting=0;
    if(access(STATE_ROOT "/router/stopping",F_OK)==0||errno!=ENOENT)return failed("shutdown");
    if(bk_present(BK_PENDING)||bk_present(BK_GUARD))return failed("restore_pending");
    switch(op){
    case 'J': return size==sizeof(struct pf_request)&&pf_do(PF_EDIT,d,NULL);
    case 'T': return size==sizeof(struct sr_request)&&sr_mutate(d);
    case 'W': case 'R': return size==0&&lease_action(op=='W');
    case 'H': return size==32&&change_lan(d,restarting);
    case 'I': return size==150&&wan_settings(d);
    case 'V': return size==1+2*RS_LEN&&rs_apply(d);
    case 'F': return size==1&&!(d[0]&~0xbfu)&&action_execute(op,d[0]);
    case 'B': case 'C': case 'E': case 'S': return !size&&action_execute(op,0);
    default: return 0;
    }
}
static int direct_action(const char *lockpath){
    char b[ACTION_BYTES+1];size_t n=fread(b,1,sizeof b,stdin);
    if(ferror(stdin)||!action_valid(b,n))return unavailable();
    /* Retain the old broker's one-action-at-a-time behavior without a
       resident process. A busy action fails closed instead of overlapping.
       Arg is a literal from the private root-owned CGI, never HTTP input. */
    int fd=action_lock(lockpath),ok=0,restarting=0;
    if(fd<0)return unavailable();
    if(strchr("KUXZ",b[64])){
        int rc=bk_web(b[64],(const unsigned char*)b+65);close(fd);return rc;
    }
    if(b[64]=='G'){
        char v[ADMIN_SIZE+1]={0};
        ok=admin_read(v);close(fd);
        if(!ok)return unavailable();
        headers(1);printf("{\"schema\":1,\"verifier\":\"%s\"}\n",v);return 0;
    }
    if(b[64]=='A')ok=management_event((const unsigned char *)b+65);
    else if(b[64]=='P')ok=admin_change(b+65);
    else ok=apply_locked(b[64],(const unsigned char*)b+65,n-65,&restarting);
#ifdef WNDR_MANAGED
    if(restarting){close(fd);headers(1);puts("{\"schema\":1,\"accepted\":true,\"restarting\":true}");return 0;}
    if(!ok&&(b[64]=='I'||b[64]=='H'||b[64]=='T'||b[64]=='J')){
        close(fd);
        FILE *console=fopen(STATE_ROOT "/dev/console","a");
        if(console){
            fprintf(console,"WNDR: %s Apply failed at %s, previous settings %s\n",
                    b[64]=='I'?"WAN":b[64]=='T'?"Static route":b[64]=='J'?"Port forwarding":"LAN",failed_at,restoration);
            fclose(console);
        }
        headers(1);
        printf("{\"schema\":1,\"accepted\":false,\"step\":\"%s\",\"restore\":\"%s\"}\n",failed_at,restoration);
        return 0;
    }
#endif
    if(tor_result){
        close(fd);headers(1);
        printf("{\"schema\":1,\"accepted\":%s,\"reason\":\"%s\",\"process_mask\":%u,"
               "\"listener_mask\":%u,\"tcp4_mask\":%u,\"tcp6_mask\":%u}\n",
               ok?"true":"false",tor_result,seen_procs,seen_ports,tcp4_mask,tcp6_mask);
        return 0;
    }
    close(fd);
    if(!ok)return unavailable();
    headers(1);puts("{\"schema\":1,\"accepted\":true}");return 0;
}
#include "panel.h"
#include "proxy-start.h"
int main(int argc,char **argv){
    if(argc>=2&&!strcmp(argv[1],"panel"))return panel(argc-2,argv+2);
    if(getuid()!=SERVER_UID||geteuid()!=SERVER_UID)return unavailable();
#ifdef WNDR_NETWORK
#ifdef WNDR_MANAGED
    if(argc==2&&(!strcmp(argv[1],"restore-recover")||!strcmp(argv[1],"restore-apply")||
       !strcmp(argv[1],"restore-verify")))return bk_boot(argv[1])?0:1;
    if(argc==2&&!strcmp(argv[1],"lan-boot")){
        if(!lan_boot())return 1;
        if(!journal_init())fputs("Cannot initialize the router log\n",stderr);
        return 0;
    }
    if(argc==2&&!strcmp(argv[1],"lan-check"))
        return lan_start_file(stdout)&&!fflush(stdout)&&!ferror(stdout)?0:1;
    if(!lan_live())return 1;
    if(argc==3&&!strcmp(argv[1],"proxy-start"))return proxy_start(argv[2]);
    if(argc==2&&!strcmp(argv[1],"forwards-boot"))return pf_boot()?0:1;
    if(argc==2&&!strcmp(argv[1],"forwards"))return direct_read('J');
    if(argc==2&&(!strcmp(argv[1],"forwards-up")||!strcmp(argv[1],"forwards-down"))){
        int ok=pf_do(!strcmp(argv[1],"forwards-up")?PF_UPLINK:PF_DOWNLINK,NULL,NULL);
        if(!ok)fprintf(stderr,"Port forwarding update failed at %s\n",failed_at);
        return ok?0:1;
    }
    if(argc==2&&!strcmp(argv[1],"routes-boot"))return sr_restore_boot()?0:1;
    if(argc==2&&!strcmp(argv[1],"routes"))return direct_read('T');
    if(argc==2&&(!strcmp(argv[1],"wan-boot")||!strcmp(argv[1],"wan-shutdown")||
                 !strcmp(argv[1],"wan-check")))return wan_lifecycle(argv[1]);
    if(argc==2&&!strcmp(argv[1],"seed-lan"))return seed_lan()?0:1;
#endif
#endif
    if(argc==2&&!strcmp(argv[1],"logs"))return direct_read('L');
    if(argc==2&&!strcmp(argv[1],"dhcp"))return direct_read('D');
    if(argc==2&&!strcmp(argv[1],"config"))return direct_read('C');
    if(argc==3&&!strcmp(argv[1],"action")&&argv[2][0]=='/')return direct_action(argv[2]);
    return 2;
}
