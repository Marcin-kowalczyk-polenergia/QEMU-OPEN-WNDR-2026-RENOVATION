/* SPDX-License-Identifier: MIT
 * Check the two active DHCP callbacks before editing the network.
 * They are fixed at build time. There is no runtime script installer.
 */
struct callback {const char *name,*text;};
#include "network-data.h"
static int network_ready(void){
    for(size_t i=0;i<sizeof callbacks/sizeof callbacks[0];i++){
        const struct callback *c=callbacks+i;
        char buf[STORE_LIMIT];
        size_t n;
        if(!regular_root_exec(c->name)||saved_read(c->name,buf,sizeof buf,&n,0)!=1||
           n!=strlen(c->text)||memcmp(c->text,buf,n))return 0;
    }
    return 1;
}
