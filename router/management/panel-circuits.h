/* SPDX-License-Identifier: MIT
 * Foreground UART only. Read both lists in one request. Never print raw
 * control lines, which can include destinations and SOCKS credentials.
 */
struct panel_circuit {
    char *id,*state,*path,*purpose,*hs;
    unsigned open,pending;
};

/* Tor uses an inline value for zero or one row, a dot-terminated block
 * for several. Both lists have numeric row IDs, so no dot unstuffing. */
static char *tor_list(char **next,const char *key)
{
    char *p=*next;
    size_t n=strlen(key);
    if(strncmp(p,"250",3)||(p[3]!='+'&&p[3]!='-')||strncmp(p+4,key,n))return NULL;
    int block=p[3]=='+';
    p+=4+n;
    if(block&&strncmp(p,"\r\n",2))return NULL;
    char *end=strstr(p,block?"\r\n.\r\n":"\r\n");
    if(!end)return NULL;
    *next=end+(block?5:2);
    *end=0;
    return block&&p!=end?p+2:p;
}

static int tor_label(const char *s)
{
    return s&&*s&&strlen(s)<=48&&strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==strlen(s);
}

static int tor_row(char *line,struct panel_circuit *c)
{
    c->id=strsep(&line," ");
    c->state=strsep(&line," ");
    if(!*c->id||strlen(c->id)>10||c->id[strspn(c->id,"0123456789")]||
       !tor_label(c->state)||!line)return 0;
    if(*line=='$')c->path=strsep(&line," ");
    /* Only the initial unquoted metadata is relevant. */
    while(line){
        char *field=strsep(&line," ");
        if(strchr(field,'"')||!strncmp(field,"SOCKS_",6))break;
        if(!strncmp(field,"PURPOSE=",8))c->purpose=field+8;
        if(!strncmp(field,"HS_STATE=",9))c->hs=field+9;
    }
    return tor_label(c->purpose)&&(!c->hs||tor_label(c->hs));
}

static void tor_hops(char *path)
{
    if(!path)fputs("no open hops",stdout);
    while(path){
        char *hop=strsep(&path,",");
        /* $fingerprint, optionally followed by ~nickname or =nickname. */
        if(hop[0]!='$'||strspn(hop+1,"0123456789abcdefABCDEF")!=40){
            putchar('?');
        }else{
            if(hop[41]=='~'||hop[41]=='='){
                const char *name=hop+42;
                size_t len=strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
                if(len&&len<=19&&!name[len])printf("%s ",name);
            }
            printf("$%.8s",hop+1);
        }
        if(path)fputs(" -> ",stdout);
    }
    putchar('\n');
}

static int tor_rows(char *reply,const char *host)
{
    char *next=reply+8; /* authentication succeeded */
    char *paths=tor_list(&next,"circuit-status=");
    char *streams=paths?tor_list(&next,"stream-status="):NULL;
    if(!streams||strcmp(next,"250 OK\r\n"))return problem("incomplete Tor circuit list");
    size_t rows=1;
    for(char *p=paths;*p;p++)if(*p=='\n')rows++;
    struct panel_circuit *table=calloc(rows,sizeof *table);
    if(!table)return problem("out of memory");
    char *save,*line;
    size_t count=0;
    for(line=strtok_r(paths,"\r\n",&save);line;line=strtok_r(NULL,"\r\n",&save)){
        if(count==rows||!tor_row(line,&table[count++]))goto invalid;
    }
    unsigned waiting=0;
    for(line=strtok_r(streams,"\r\n",&save);line;line=strtok_r(NULL,"\r\n",&save)){
        strsep(&line," "); /* stream ID */
        char *state=strsep(&line," "),*id=strsep(&line," ");
        if(!id||!line||!*line)goto invalid;
        if(host){
            char *port=strrchr(line,':');
            if(!port)continue;
            *port=0;
            if(strcasecmp(line,host))continue;
        }
        if(!strcmp(id,"0")){waiting++;continue;}
        for(size_t i=0;i<count;i++){
            if(strcmp(table[i].id,id))continue;
            if(!strcmp(state,"SUCCEEDED"))table[i].open++;
            else table[i].pending++;
            break;
        }
    }
    unsigned shown=0;
    for(size_t i=0;i<count;i++){
        struct panel_circuit *c=&table[i];
        if(host&&!c->open&&!c->pending)continue;
        printf("%s %s %s",c->id,c->state,c->purpose);
        if(c->hs)printf(" %s",c->hs);
        printf("  %u open, %u pending\n  ",c->open,c->pending);
        tor_hops(c->path);
        shown++;
    }
    if(waiting)printf("%u stream%s waiting for a circuit\n",waiting,waiting==1?"":"s");
    if(!shown&&!waiting)puts(host?"No matching live stream.":"No circuits yet.");
    free(table);
    return 0;
invalid:
    free(table);
    return problem("unexpected Tor circuit or stream record");
}

static int panel_circuits(const char *host)
{
    unsigned procs;
    if(!tor_processes(&procs)||proxy_conflict)return problem("cannot identify supervised Tor");
    if(!(procs&PROC_TOR))return problem("Tor is not running");
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(fd<0)return problem("Tor control socket unavailable");
    size_t cap=128*1024;
    char *reply=malloc(cap);
    int ok=reply&&!tor_getinfo(fd,TOR_CIRCUITS,reply,cap);
    close(fd);
    int rc=ok?tor_rows(reply,host):problem("Tor circuit list unavailable or too large");
    free(reply);
    return rc;
}
