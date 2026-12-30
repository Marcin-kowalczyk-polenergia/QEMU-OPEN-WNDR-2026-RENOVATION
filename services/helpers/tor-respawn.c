#include<stdio.h>
#include <unistd.h> //"am i root?" check
#include <stdbool.h> //root check
int main(){
//int debug =1;
int ckerror=-9;
ckerror=system("killall tor");
  //ckerror=system("killall polipo"); //uncomment if you want to reload polipo susbsystem as well. By default it's being left as-is as it looked completely stable on the long-run-tests
  if( access( "/usr/tmp/torrc", F_OK ) != -1 ) {/*ALL IS WELL - NOP*/} else {
   ckerror=system("tor-preinit");
  // file doesn't exist
  }//ALL IS /NOT/ WELL - RELOAD SYSTEMS
  
  ckerror=system("tor --DataDirectory /tmp -f /usr/tmp/torrc");

//if (debug==1){printf("debug entered tor-respawn \n");ckerror=execl("/root/Desktop/SRC/tor-util/i386-tor-monitor","i386-tor-monitor",NULL);
//}else{

 ckerror=execl("/usr/sbin/tor-monitor","tor-monitor",NULL);
//}//dbg else
  if(ckerror==-1){printf("SYSTEM ALERT! Operation Attempt Failed :(\n"); return -1;}else{return 0; }
}
