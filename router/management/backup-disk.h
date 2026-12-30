/* SPDX-License-Identifier: MIT
 * Boot-only journal for the three saved settings stores. No services are
 * running while they are being renamed. All paths share the state volume. */
#define BK_PENDING DISK "/.restore-next-v1"
#define BK_GUARD DISK "/.restore-undo-v1"
#define BK_LOCAL DISK "/.console-backup-v1"
#define BK_RESULT STATE_ROOT "/router/restore.result"
static const char *const bk_orig[]={DISK "/nvram.commit",SR_FILE,PF_DISK};
static const char *const bk_undo[]={DISK "/.undo-nv-v1",DISK "/.undo-sr-v1",DISK "/.undo-pf-v1"};
static int bk_present(const char *path){
    struct stat s;
    if(lstat(path,&s))return errno==ENOENT?0:-1;
    return S_ISREG(s.st_mode)&&s.st_uid==SERVER_UID&&s.st_nlink==1&&!(s.st_mode&077)?1:-1;
}
static int bk_sync(void){
    int d=open(DISK,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(d<0)return 0;
    int ok=!fsync(d);close(d);return ok;
}
static int bk_drop(const char *path){return !unlink(path)||errno==ENOENT;}
static int bk_idle(void){
    return disk_ok()&&!bk_present(BK_PENDING)&&!bk_present(BK_GUARD)&&
        access(STATE_ROOT "/router/stopping",F_OK)&&errno==ENOENT;
}
static void bk_note(char result){
    (void)saved_write(STATE_ROOT "/router",BK_RESULT,&result,1);
    fprintf(stderr,"WNDR: settings restore %s\n",result=='Y'?"verified":result=='N'?"rolled back":"rejected");
}
static const char *bk_status(void){
    char c=0;size_t n=0;
    if(bk_present(BK_PENDING)==1)return "pending";
    if(saved_read(BK_RESULT,&c,1,&n,1)!=1||n!=1)return "none";
    return c=='Y'?"restored":c=='N'?"rolled back":"rejected";
}
static int bk_clean(void){
    for(int i=0;i<3;i++)if(!bk_drop(bk_undo[i]))return 0;
    return bk_sync();
}
/* Removing the guard is the commit point. Pending must be durably gone
 * first. A reset at any earlier point replays the rollback, even midway
 * through a previous rollback. A missing original is itself saved state. */
static int bk_close_journal(void){
    if(!bk_drop(BK_PENDING)||!bk_sync()||unlink(BK_GUARD)||!bk_sync())return 0;
    (void)bk_clean();return 1;
}
static int bk_rollback(void){
    unsigned char g[6];size_t n;
    if(saved_read(BK_GUARD,g,sizeof g,&n,1)!=1||n!=6||memcmp(g,"UND1",4)||
       g[4]>7||(g[4]^g[5])!=255)return 0;
    for(int i=0;i<3;i++){
        if(g[4]&(1u<<i)){
            int present=bk_present(bk_undo[i]);
            if(present<0)return 0;
            if(present){if(rename(bk_undo[i],bk_orig[i]))return 0;}
            else if(bk_present(bk_orig[i])!=1)return 0;
        }else if(!bk_drop(bk_orig[i]))return 0;
    }
    if(!bk_sync()||!bk_drop(NVRAM_DB)||!bk_close_journal())return 0;
    bk_note('N');return 1;
}
static int bk_begin(void){
    unsigned char g[6]={'U','N','D','1',0,0};
    if(bk_present(BK_GUARD)||!bk_clean())return 0;
    for(int i=0;i<3;i++){
        int present=bk_present(bk_orig[i]);
        if(present<0)return 0;
        if(present)g[4]|=1u<<i;
    }
    g[5]=g[4]^255;
    if(!saved_write(DISK,BK_GUARD,g,sizeof g))return 0;
    for(int i=0;i<3;i++)
        if((g[4]&(1u<<i))&&rename(bk_orig[i],bk_undo[i]))return 0;
    return bk_sync();
}
