#include<stdio.h> 


//busybox tor STOP tiny-util Author Marcin Kowalczyk 28.6.2013
//system reconstruction 0n 16.13.2014 by Marcin Kowalczyk
//binaries now silent if no error to reduce jitter
//monitor shellscript depricated- binaries juggle with execl instead
int main(){
int ckerror=-9;

//printf(" Stopping T0R...\n" );
ckerror=system("killall tor-monitor");
ckerror=system("killall tor-respawn");
ckerror=system("killall tor");
ckerror=system("killall polipo");
//printf(".onion resolution disabled. You now have to use tor-enable instead of tor-start to bring everything back up.\n");
if(ckerror==-1){printf("Operation Attempt Failed :(\n"); return -1;}else{
/*printf("Operation Complete. T0R is now N0T RUNNING.\n");*/
return 0; }





}
