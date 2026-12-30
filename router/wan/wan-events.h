/* SPDX-License-Identifier: MIT
 * On actual WAN transitions reuse the configured router-operation filter.
 * A missing ICMP reply cannot establish disconnection. Never change routes
 * or the dashboard status on logging failures. No polling added.
 */
#include "journal.h"
static void wan_transition(struct in_addr *connected,const struct sample *s){
    char message[96];
    if(s->state==REACHABLE&&s->cfg.ip.s_addr&&s->cfg.ip.s_addr!=connected->s_addr){
        char addr[INET_ADDRSTRLEN];
        if(!inet_ntop(AF_INET,&s->cfg.ip,addr,sizeof addr))return;
        snprintf(message,sizeof message,"[Internet connected] IP address: %s,",addr);
        *connected=s->cfg.ip;
    }else if(s->state==DOWN&&connected->s_addr&&
             (s->cfg.reason==NO_INTERFACE||s->cfg.reason==ADMIN_DOWN||
              s->cfg.reason==NO_CARRIER||s->cfg.reason==NO_IPV4)){
        strcpy(message,"[Internet disconnected]");
        connected->s_addr=0;
    }else return;
    (void)journal_network(message);
}
