//Marcin Kowalczyk 16.03.2014 Tor monitor executable for any MIPS I  capable system 
//  2 //this program replaces old cumbersome init.d shellscript. Along with this iteration tor-enable,tor-disable,tor-preinit,tor-reboot are also being revised do make sure You are using the newest executables as they are NOT backwards compatible. Sorry, but to go forward you must leave the past behind
 //thus only valid binaries now are tor-preinit,tor-monitor,tor-enable,tor-disable
  //manually invoke ONLY tor-enable and tor-disable
#include<stdio.h>
#include <unistd.h>
#include <stdbool.h>
//reloader code referrence 
//i//void* posix(){
 //int ckerror=-9;
 // ckerror=system("killall tor");
//     //ckerror=system("killall polipo"); //uncomment if you want to reload polipo susbsystem as well. By default it's being left as-is as it looked completely stable on the long-run-tests
 //    if( access( "/usr/tmp/torrc", F_OK ) != -1 ) {/*ALL IS WELL - NOP*/} else {
 //     ckerror=system("tor-preinit");
    // file doesn't exist
   // }//ALL IS /NOT/ WELL - RELOAD SYSTEMS
// / /
//    ckerror=system("tor --DataDirectory /tmp -f /usr/tmp/torrc");
//    if(ckerror==-1){printf("SYSTEM ALERT! Operation Attempt Failed :(\n"); return -1;}else{return 0; }
//
//}
int main(){
int ckerror=-9;
//int debug=1;
//if(debug==1){printf("debug-entered tor-monitor\n");sleep(30);ckerror=execl("/root/Desktop/SRC/tor-util/i386-tor-respawn","i386-tor-respawn",NULL); }else{ //debug if - deactivate post debug 

sleep(21600);
ckerror=execl("/usr/sbin/tor-respawn","tor-respawn",NULL);

//} //dbg if-deactivate after debug
if(ckerror==-1){printf("SYSTEM ALERT! Operation Attempt Failed :(\n"); return -1;}else{return 0; }

}

