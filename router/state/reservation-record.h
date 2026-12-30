#include <strings.h>
enum {RS_LEN=30,RS_OLD=27,RS_MAX=64};
struct reservations {unsigned char row[RS_MAX][RS_LEN];unsigned n;};
static int rs_valid(const unsigned char *r,const struct lan_plan *plan){
    size_t i=10;
    if(!lan_client(plan,lan_word(r))||(r[4]&1)||!memcmp(r+4,"\0\0\0\0\0\0",6)||!r[10]||r[10]==' ')return 0;
    for(;i<RS_LEN&&r[i];i++)
        if(!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._- ",r[i]))return 0;
    if(r[i-1]==' ')return 0;
    for(;i<RS_LEN;i++)if(r[i])return 0;
    return 1;
}
static int rs_unique_for(const struct reservations *s,const struct lan_plan *plan){
    for(unsigned i=0;i<s->n;i++){
        const unsigned char *a=s->row[i];
        if(!rs_valid(a,plan))return 0;
        for(unsigned j=0;j<i;j++){
            const unsigned char *b=s->row[j];
            if(!memcmp(a,b,4)||!memcmp(a+4,b+4,6)||
               (memcmp(a+10,"--\0",3)&&!strncasecmp((const char*)a+10,(const char*)b+10,20)))return 0;
        }
    }
    return 1;
}
static int rs_unique(const struct reservations *s){return rs_unique_for(s,&lan_now);}
/* Stage 3d wrote one host octet, six MAC bytes and a twenty-byte name. */
static int rs_legacy(struct reservations *s,const unsigned char *data,size_t n){
    if(n>RS_MAX*RS_OLD||n%RS_OLD)return 0;
    memset(s,0,sizeof *s);
    s->n=n/RS_OLD;
    for(unsigned i=0;i<s->n;i++,data+=RS_OLD){
        if(data[0]<2||data[0]>254)return 0;
        lan_put(s->row[i],(lan_now.ip&~255u)|data[0]);
        memcpy(s->row[i]+4,data+1,RS_OLD-1);
    }
    return rs_unique(s);
}
/* lanCgiReserveIp uses three parallel lists. The firmware defaults for
 * the addresses are empty and the name key is absent. Only consult a 3d
 * record before the first NVRAM edit. Explicit empty keys mean deleted. */
enum {RS_WIDTH=21*RS_MAX+1};
static const char *const rs_keys[]={"dhcp_resrv_ip","dhcp_resrv_mac","dhcp_devname"};
struct rs_lists {char value[3][RS_WIDTH];};
static int rs_fetch(struct rs_lists *lists){
    return nv_fields(3,rs_keys,RS_WIDTH,lists->value);
}
static int rs_decode(struct reservations *s,const struct rs_lists *in){
    struct rs_lists copy=*in;
    char *ip=NULL,*mac=NULL,*names=copy.value[2];
    int named=!!*names;
    memset(s,0,sizeof *s);
    char *a=strtok_r(copy.value[0]," ",&ip);
    char *b=strtok_r(copy.value[1]," ",&mac);
    while(a&&b){
        unsigned char addr[4];
        char *name=named?strsep(&names,"|"):"--";
        if(s->n==RS_MAX||!name||!*name||strlen(name)>20||
           inet_pton(AF_INET,a,addr)!=1||!lan_local(addr)||strlen(b)!=17)return 0;
        unsigned char *r=s->row[s->n++];
        memcpy(r,addr,4);
        for(unsigned j=0;j<6;j++){
            char byte[3]={b[3*j],b[3*j+1],0};
            if((j&&b[3*j-1]!=':')||strspn(byte,"0123456789ABCDEFabcdef")!=2)return 0;
            r[4+j]=(unsigned char)strtoul(byte,NULL,16);
        }
        memcpy(r+10,name,strlen(name));
        a=strtok_r(NULL," ",&ip);b=strtok_r(NULL," ",&mac);
    }
    return !a&&!b&&(!named||!names)&&rs_unique(s);
}
