/* SPDX-License-Identifier: MIT
 * One independent console slot on the settings disk. No argument is a path.
 * A local operator can recover even when DHCP is off. */
static int bk_panel(const char *op,const char *sub){
    struct bk_file f;
    struct bk_plan p;
    if(!strcmp(op,"restore")&&!strcmp(sub,"status")){
        printf("Restore this boot: %s\n",bk_status());return 0;
    }
    if(!bk_idle())return problem("storage unavailable or restart in progress");
    if(!strcmp(op,"backup")){
        if(strcmp(sub,"save")&&strcmp(sub,"replace"))return syntax();
        int slot=bk_present(BK_LOCAL);
        if(slot<0)return problem("invalid backup slot");
        if(slot&&!strcmp(sub,"save"))return problem("backup exists, use backup replace");
        if(!lan_live()||!bk_export(&f)||!saved_write(DISK,BK_LOCAL,&f,sizeof f))
            return problem("backup could not be verified");
        puts("Saved console backup on the settings disk");return 0;
    }
    if(strcmp(sub,"check")&&strcmp(sub,"yes"))return syntax();
    if(!bk_read(BK_LOCAL,&f,&p))return problem("no valid console backup");
    printf("%s at %s  mask %s  DHCP %s  WAN %s\n%u reservations, %u routes, %u forwards\n",
           f.lan+3,p.lan.address,p.lan.netmask,f.lan[0]?"on":"off",p.wan.v[PROTO],f.nr,f.ns,f.nf);
    if(!strcmp(sub,"check")){puts("Settings unchanged");return 0;}
    sigset_t block;
    sigemptyset(&block);
    sigaddset(&block,SIGINT);sigaddset(&block,SIGQUIT);sigaddset(&block,SIGTSTP);
    if(sigprocmask(SIG_BLOCK,&block,NULL)||!bk_queue(&f))return problem("could not confirm restore request");
    puts("Restore queued. Reboot requested");return 0;
}
