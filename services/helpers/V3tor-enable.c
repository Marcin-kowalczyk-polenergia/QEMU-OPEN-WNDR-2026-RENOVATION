#include<stdio.h> 
#include <unistd.h> //"am i root?" check
#include <stdbool.h> //root check
//busybox tor plus .onion resolve  tiny-util enabler Author Marcin Kowalczyk 28.6.2013
//V2tor-enable.c is now depricated this version is cleaned up and utilizes newest monitor binaries NOT backward compatible M0D by MarCi|\| K0|/\|a|_czyk 16.03.2014
int main(){
int ckerror=-9;
if( access( "/usr/tmp/torrc", F_OK ) != -1 ) {
/*NOP*/
} else {
ckerror=system("tor-preinit");
    // file doesn't exist
}
ckerror=system("tor --DataDirectory /tmp -f /usr/tmp/torrc");
ckerror=system("tor-monitor &");
// ckerror=system("/etc/init.d/tor-watchdog.sh &"); //obsolete replaced by binary execed in line #14
ckerror=system("polipo -c /etc/polipo/config &");

if(ckerror==-1){printf("Operation Attempt Failed :(\n"); return -1;}else{return 0; }}
