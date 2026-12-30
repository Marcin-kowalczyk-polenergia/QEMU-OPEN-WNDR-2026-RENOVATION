/* SPDX-License-Identifier: MIT
 * Volatile 256-entry log shared with the DHCP and WAN event writers.
 * The controller runs before any of the producers at initial LAN setup.
 */
#include "journal.h"
static int current_filter(uint32_t *mask){
    char v[64],*end;
    if(!config_get(0,v)||!v[0]||strspn(v,"0123456789")!=strlen(v))return 0;
    errno=0;
    unsigned long x=strtoul(v,&end,10);
    if(errno||*end||x>0xffffffffUL)return 0;
    *mask=(uint32_t)x;
    return 1;
}
static int journal_init(void){
    uint32_t mask;
    if(!current_filter(&mask))return 0;
    /* Same 12-byte little-endian header as the in-guest journal writer.
     * Both the row count and next slot start at zero. Never truncate a log. */
    unsigned char h[HEADER]={0x31,0x4c,0x47,0x41};
    for(unsigned i=0;i<4;i++)h[8+i]=(unsigned char)(mask>>(i*8));
    int fd=open(AGLOG_STORE,O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)return errno==EEXIST;
    int ok=!ftruncate(fd,SIZE)&&pwrite(fd,h,sizeof h,0)==(ssize_t)sizeof h;
    if(!ok)unlink(AGLOG_STORE);
    close(fd);
    return ok;
}
static int management_event(const unsigned char *data){
    uint32_t mask;
    if((data[0]!=1&&data[0]!=2)||!current_filter(&mask))return 0;
    if(!(mask&4))return 1;
    char peer[INET_ADDRSTRLEN],msg[AGLOG_TEXT_MAX+1];
    struct in_addr address;
    memcpy(&address,data+1,sizeof address);
    if(!address.s_addr||!inet_ntop(AF_INET,&address,peer,sizeof peer))return 0;
    int n=snprintf(msg,sizeof msg,"[%s] from source %s,",
                   data[0]==1?"Admin login":"Admin login failure",peer);
    return n>0&&(size_t)n<sizeof msg&&journal_admin(msg);
}
