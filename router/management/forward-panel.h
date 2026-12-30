/* SPDX-License-Identifier: MIT */
static Form *pf_input(const char *name,const char *proto,const char *ext,
                      const char *address,const char *local,int active){
    Form *r=object();
    add_text(r,"name",name);add_text(r,"protocol",proto);add_text(r,"external",ext);
    add_text(r,"address",address);add_text(r,"internal",local);add_flag(r,"active",active);
    return r;
}
static Form *pf_stored(const struct pf_row *r,int enabled){
    char e[12],l[12],ip[16];
    return pf_input(r->name,pf_protocol(r->proto),pf_span(r->ext,e),
                    lan_text(lan_word(r->ip),ip),pf_span(r->local,l),enabled);
}
static int panel_forward(int n,char **v){
    int add=!strcmp(v[0],"add"),edit=!strcmp(v[0],"edit"),del=!strcmp(v[0],"delete");
    int enable=toggle(v[0]);
    if(!((add&&n==7)||(edit&&n==8)||((del||enable>=0)&&n==2)))return syntax();
    Form *before=NULL,*after=NULL;
    if(!add){
        struct pf_table t;
        if(!pf_read(&t))return problem("forwarding settings unavailable");
        unsigned i=0;
        while(i<t.n&&strcasecmp(t.rows[i].name,v[1]))i++;
        if(i==t.n)return problem("service name not found");
        before=pf_stored(t.rows+i,t.rows[i].active);
        if(enable>=0)after=pf_stored(t.rows+i,enable);
    }
    if(add||edit){
        char **row=v+1+edit;
        int a=toggle(row[5]);
        if(a<0){json_object_put(before);return syntax();}
        after=pf_input(row[0],row[1],row[2],row[3],row[4],a);
    }
    return row_change('J',enable>=0?"edit":v[0],before,after);
}
