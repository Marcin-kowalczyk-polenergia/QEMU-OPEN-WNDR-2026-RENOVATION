/* SPDX-License-Identifier: MIT
 * Local operator entry. No listener, HTTP, CGI session key, raw action code,
 * command interpreter or per-user console state. One foreground invocation.
 */
#include <termios.h>
#include <json-c/json.h>
#include "forms.h"
#include "static-form.h"
#include "forward-form.h"

static int problem(const char *text){
    fprintf(stderr,"nvram panel: %s\n",text);
    return 1;
}
static int syntax(void){
    fputs("Check arguments. Try nvram panel help\n",stderr);
    return 2;
}
static void panel_help(void){
    puts("nvram panel COMMAND\n"
         "  status | clients | stats [SECONDS] | lan | wan | tor | route | forward | reserve | log\n"
         "  connections [tcp|udp] | firewall    Show live IPv4 state\n"
         "  forward add NAME tcp|udp|both WANPORT LANIP LANPORT on|off\n"
         "  forward edit OLDNAME NAME tcp|udp|both WANPORT LANIP LANPORT on|off\n"
         "  forward on|off|delete NAME   Ports may be equal length ranges, e.g. 9000-9003\n"
         "  route add NAME DEST/PREFIX VIA METRIC on|off\n"
         "  route edit OLDNAME NAME DEST/PREFIX VIA METRIC on|off\n"
         "  route on|off|delete NAME\n"
         "  reserve add IP MAC NAME | reserve edit OLDIP IP MAC NAME | reserve delete IP\n"
         "  lan set [name=NAME] [ip=IP/PREFIX] [dhcp=on|off] [first=IP] [last=IP] [reboot]\n"
         "  wan release|renew | wan set|dhcp [OPTIONS] | wan static IP/PREFIX GW [OPTIONS]\n"
         "    OPTIONS   dns=auto|IP[,IP]  mac=default|MAC  host=NAME  domain=DOMAIN\n"
         "  backup save|replace | restore check|yes|status    Private console slot\n"
         "  tor [watch] | tor on|off | tor circuits [HOST]\n"
         "  log filter [MASK] | log clear yes | reboot yes\n"
         "  json state|ports|clients|services|wan|dhcp|config|routes|forwards|logs\n"
         "Writes apply immediately. LAN address changes require the word reboot.\n"
         "Poll stats every 5 to 86400 seconds. Ctrl-C stops polling.");
}
static int at_console(void){
    struct stat expected,actual;
    return getuid()==0&&geteuid()==0&&
        !stat("/dev/ttyS0",&expected)&&S_ISCHR(expected.st_mode)&&
        !fstat(STDIN_FILENO,&actual)&&S_ISCHR(actual.st_mode)&&
        expected.st_rdev==actual.st_rdev&&tcgetpgrp(STDIN_FILENO)==getpgrp();
}
/* The web and UART transports share the controller's action lock and
 * transaction code. Never allow Ctrl-C to leave a half-applied profile. */
static int lock_panel(void){
    int fd=action_lock(STATE_ROOT "/router/action.lock");
    if(fd<0)problem("settings busy or lock unavailable");
    return fd;
}
static int panel_apply(char op,const unsigned char *data,size_t size){
    if(!at_console())return problem("foreground console required");
    sigset_t block;
    sigemptyset(&block);
    sigaddset(&block,SIGINT);sigaddset(&block,SIGQUIT);sigaddset(&block,SIGTSTP);
    if(sigprocmask(SIG_BLOCK,&block,NULL))return problem("cannot protect Apply");
    int restarting=0;
    int ok=apply_locked(op,data,size,&restarting);
    if(!ok){
        if(tor_result)fprintf(stderr,"Tor %s (processes %u, listeners %u)\n",tor_result,seen_procs,seen_ports);
        else if(op=='J'||op=='T'||op=='H'||op=='I'||!strcmp(failed_at,"shutdown"))
            fprintf(stderr,"Apply failed at %s, previous settings %s\n",failed_at,restoration);
        else problem("action refused or unconfirmed, check current state");
        return 1;
    }
    puts(restarting||op=='B'?"Reboot requested":"OK");
    return 0;
}
static int decimal(const char *s,unsigned max){
    if(!s||!*s||(*s=='0'&&s[1])||strlen(s)>5||strspn(s,"0123456789")!=strlen(s))return -1;
    unsigned n=(unsigned)atoi(s);
    return n<=max?(int)n:-1;
}
static int toggle(const char *s){return !strcmp(s,"on")?1:!strcmp(s,"off")?0:-1;}
static int split_ip(const char *s,char ip[16],char mask[16]){
    const char *slash=strchr(s,'/');
    int bits=slash?decimal(slash+1,32):-1;
    if(bits<1||slash==s||slash-s>=16)return 0;
    memcpy(ip,s,(size_t)(slash-s));ip[slash-s]=0;
    struct in_addr a;
    return inet_pton(AF_INET,ip,&a)==1&&lan_text(UINT32_MAX<<(32-bits),mask);
}
#include "panel-view.h"
#include "panel-circuits.h"
#include "panel-set.h"
#include "panel-connections.h"
#include "panel-firewall.h"

#include "backup-panel.h"
static int panel(int n,char **v){
    if(!at_console())return problem("use the foreground root shell on ttyS0");
    if(n==0||(n==1&&!strcmp(v[0],"help"))){panel_help();return 0;}
    if(!strcmp(v[0],"firewall"))return n==1?panel_firewall():syntax();
    if(!strcmp(v[0],"connections")){
        if(n==1)return panel_connections(0);
        if(n==2&&!strcmp(v[1],"tcp"))return panel_connections(IPPROTO_TCP);
        if(n==2&&!strcmp(v[1],"udp"))return panel_connections(IPPROTO_UDP);
        return syntax();
    }
    /* Recovery reads and the normal reboot request must still work
     * when br0 has no address. Never guess a subnet for a transaction. */
    if((!strcmp(v[0],"forward")||!strcmp(v[0],"route")||!strcmp(v[0],"reserve")||!strcmp(v[0],"lan")||
        (n>1&&!strcmp(v[0],"wan"))||(n==2&&!strcmp(v[0],"json")&&
          (!strcmp(v[1],"forwards")||!strcmp(v[1],"routes")||!strcmp(v[1],"config"))))&&!lan_live())
        return problem("no live LAN address, check br0 and the saved LAN profile");
    if(n==1)return panel_show(v[0]);
    if(n==2&&!strcmp(v[0],"tor")&&!strcmp(v[1],"watch"))return panel_tor_detail(1);
    if(n>=2&&!strcmp(v[0],"tor")&&!strcmp(v[1],"circuits"))
        return n<=3?panel_circuits(n==3?v[2]:NULL):syntax();
    if(n==2&&!strcmp(v[0],"json"))return panel_json(v[1]);
    if(n==2&&!strcmp(v[0],"stats")){
        int interval=decimal(v[1],86400);
        return interval>=5?panel_stats(interval):syntax();
    }
    if(n==2&&!strcmp(v[0],"log")&&!strcmp(v[1],"filter"))return panel_filter();
    int fd=lock_panel();
    if(fd<0)return 1;
    int rc=n==2&&(!strcmp(v[0],"backup")||!strcmp(v[0],"restore"))?
        bk_panel(v[0],v[1]):panel_write(v[0],n-1,v+1);
    close(fd);
    return rc;
}
