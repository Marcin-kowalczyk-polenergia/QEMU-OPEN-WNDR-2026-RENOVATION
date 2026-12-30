/* Each service may listen only in the kernel's IPv6 socket table, even
   when a dual-stack socket accepts IPv4. A missing table is allowed only
   for IPv6 on a kernel built without IPv6. Read only LISTEN rows. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#ifndef STATE_ROOT
#define STATE_ROOT ""
#endif
static int tor_table(const char *path,int ipv6,unsigned *bits){
    *bits=0;
    FILE *f=fopen(path,"r");
    if(!f)return ipv6&&errno==ENOENT;
    unsigned port,state;
    char line[512],addr[33];
    int ok=0;
    if(fgets(line,sizeof line,f)&&strstr(line,"local_address"))ok=1;
    while(ok&&fgets(line,sizeof line,f)){
        if(!strchr(line,'\n')||sscanf(line,"%*u: %32[0-9A-Fa-f]:%4x %*s %2x",addr,&port,&state)!=3||
           strlen(addr)!=(ipv6?32u:8u)){ok=0;break;}
        if(state==10)*bits|=port==9048?1u:port==9049?2u:port==9051?4u:0u;
    }
    ok=ok&&!ferror(f);fclose(f);return ok;
}
static unsigned tcp4_mask,tcp6_mask;
static int tor_listeners(unsigned *mask){
    int a=tor_table(STATE_ROOT "/proc/net/tcp",0,&tcp4_mask);
    int b=tor_table(STATE_ROOT "/proc/net/tcp6",1,&tcp6_mask);
    *mask=tcp4_mask|tcp6_mask;
    return a&&b;
}
