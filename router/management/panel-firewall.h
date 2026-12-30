/* SPDX-License-Identifier: MIT
 * Decode the flat IPv4 filter and nat tables supported by this router.
 * Keep packet and byte counters. Reject a layout we cannot describe.
 */
static int diag_if(const char *label,const char name[IFNAMSIZ],const unsigned char mask[IFNAMSIZ]){
    size_t n=strnlen(name,IFNAMSIZ);
    if(n==IFNAMSIZ)return 0;
    for(size_t i=0;i<IFNAMSIZ;i++){
        if(mask[i]!=(n&&i<=n?255:0))return 0;
        if(i<n&&(name[i]<'!'||name[i]>'~'))return 0;
    }
    if(n)printf(" %s=%s",label,name);
    return 1;
}
static int diag_ip(const char *label,struct in_addr ip,struct in_addr mask){
    uint32_t m=ntohl(mask.s_addr);
    if(!m)return !ip.s_addr;
    if(~m&(~m+1u))return 0;
    char a[INET_ADDRSTRLEN];
    if(!inet_ntop(AF_INET,&ip,a,sizeof a))return 0;
    printf(" %s=%s",label,a);
    if(m!=UINT32_MAX)printf("/%d",__builtin_popcount(m));
    return 1;
}
static int diag_ports(const char *what,const uint16_t p[2]){
    if(p[0]>p[1])return 0;
    if(!p[0]&&p[1]==65535)return 1;
    printf(" %s=%u",what,p[0]);
    if(p[0]!=p[1])printf("-%u",p[1]);
    return 1;
}
static int diag_match(const struct xt_entry_match *m,unsigned proto){
    if(m->u.user.revision)return 0;
    if(!strcmp(m->u.user.name,"state")){
        struct xt_state_info s;
        if(m->u.match_size!=XT_ALIGN(sizeof *m+sizeof s))return 0;
        memcpy(&s,m->data,sizeof s);
        const unsigned known[]={XT_STATE_BIT(IP_CT_NEW),XT_STATE_BIT(IP_CT_ESTABLISHED),XT_STATE_BIT(IP_CT_RELATED)};
        const char *names[]={"NEW","ESTABLISHED","RELATED"};
        const char *sep=" state=";
        if(!s.statemask)return 0;
        for(unsigned j=0;j<3;j++)if(s.statemask&known[j]){
            printf("%s%s",sep,names[j]);sep=",";s.statemask&=~known[j];
        }
        return !s.statemask;
    }
    if(proto==IPPROTO_TCP&&!strcmp(m->u.user.name,"tcp")){
        struct xt_tcp t;
        if(m->u.match_size!=XT_ALIGN(sizeof *m+sizeof t))return 0;
        memcpy(&t,m->data,sizeof t);
        return !t.invflags&&!t.option&&!t.flg_mask&&!t.flg_cmp&&
            diag_ports("sport",t.spts)&&diag_ports("dport",t.dpts);
    }
    if(proto==IPPROTO_UDP&&!strcmp(m->u.user.name,"udp")){
        struct xt_udp u;
        if(m->u.match_size!=XT_ALIGN(sizeof *m+sizeof u))return 0;
        memcpy(&u,m->data,sizeof u);
        return !u.invflags&&diag_ports("sport",u.spts)&&diag_ports("dport",u.dpts);
    }
    return 0;
}
static int diag_verdict(const struct xt_entry_target *t,int policy){
    if(t->u.user.revision)return 0;
    const char *name=t->u.user.name;
    if(!*name){
        struct xt_standard_target s;
        if(t->u.target_size!=XT_ALIGN(sizeof s))return 0;
        memcpy(&s,t,sizeof s);
        if(s.verdict==-(int)NF_ACCEPT-1)printf(" ACCEPT");
        else if(s.verdict==-(int)NF_DROP-1)printf(" DROP");
        else return 0;
        return 1;
    }
    struct nf_nat_ipv4_multi_range_compat map;
    if(policy||t->u.target_size!=XT_ALIGN(sizeof *t+sizeof map))return 0;
    memcpy(&map,t->data,sizeof map);
    const struct nf_nat_ipv4_range *r=map.range;
    if(map.rangesize!=1)return 0;
    if(!strcmp(name,"MASQUERADE")&&!r->flags){
        printf(" MASQUERADE");return 1;
    }
    if(strcmp(name,"DNAT")||r->flags!=(NF_NAT_RANGE_MAP_IPS|NF_NAT_RANGE_PROTO_SPECIFIED)||
       r->min_ip!=r->max_ip||r->min.all!=r->max.all)return 0;
    char a[INET_ADDRSTRLEN];
    if(!inet_ntop(AF_INET,&r->min_ip,a,sizeof a))return 0;
    printf(" DNAT %s:%u",a,(unsigned)ntohs(r->min.all));
    return 1;
}
static int diag_rule(struct ipt_entry *e,const char *chain,int policy){
    const struct ipt_ip *ip=&e->ip;
    if(ip->flags||ip->invflags)return 0;
    printf("%s",chain);
    if(!diag_if("in",ip->iniface,ip->iniface_mask)||!diag_if("out",ip->outiface,ip->outiface_mask)||
       !diag_ip("src",ip->src,ip->smsk)||!diag_ip("dst",ip->dst,ip->dmsk))return 0;
    if(ip->proto==IPPROTO_TCP)printf(" tcp");
    else if(ip->proto==IPPROTO_UDP)printf(" udp");
    else if(ip->proto)printf(" proto=%u",ip->proto);
    for(unsigned j=sizeof *e;j<e->target_offset;){
        const struct xt_entry_match *m=(const void*)((const unsigned char*)e+j);
        if(!diag_match(m,ip->proto))return 0;
        j+=m->u.match_size;
    }
    printf("%s",policy?" policy":" ->");
    if(!diag_verdict(ipt_get_target(e),policy))return 0;
    printf(" pkts=%llu bytes=%llu\n",(unsigned long long)e->counters.pcnt,(unsigned long long)e->counters.bcnt);
    return 1;
}
/* pf_read_image has already walked every aligned match, target and entry. */
static int diag_table(struct pf_image *a){
    static const char *chain[]={"PREROUTING","INPUT","FORWARD","OUTPUT","POSTROUTING"};
    printf("[%s]\n",a->info.name);
    unsigned off=0;
    for(unsigned h=0;h<NF_INET_NUMHOOKS;h++)if(a->info.valid_hooks&(1u<<h)){
        if(off!=a->info.hook_entry[h])return 0;
        for(;;){
            if(off>=a->info.size||off>a->info.underflow[h])return 0;
            struct ipt_entry *e=(void*)(a->data+off);
            int last=off==a->info.underflow[h];
            if(!diag_rule(e,chain[h],last))return 0;
            off+=e->next_offset;
            if(last)break;
        }
    }
    if(off>=a->info.size)return 0;
    struct ipt_entry *end=(void*)(a->data+off);
    return off+end->next_offset==a->info.size&&!strcmp(ipt_get_target(end)->u.user.name,"ERROR");
}
static int panel_firewall(void){
    int fd=pf_socket();
    if(fd<0){perror("IPv4 tables");return 1;}
    struct pf_image image;
    for(int k=0;k<2;k++){
        if(!pf_read_image(fd,k,&image,1)||!diag_table(&image)){
            close(fd);fprintf(stderr,"\nIPv4 %s table incomplete or unsupported\n",k?"nat":"filter");
            return 1;
        }
    }
    close(fd);
    return ferror(stdout)?1:0;
}
