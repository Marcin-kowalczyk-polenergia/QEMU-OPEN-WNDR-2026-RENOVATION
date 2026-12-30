#include<stdio.h> 
#include <unistd.h> //"am i root?" check
#include <stdbool.h> //root check
//micro script to generate static torrc on the fly Author Marcin Kowalczyk created 89.6.2013 @23:17:50
int main(){
int ckerror=-9;
//setup requied file access
// TODO: replace with polipo ckerror=system("/usr/sbin/privoxy --no-daemon /etc/privoxy/config &"); //needed to go to them .onion placez
//printf(".onion module should be up by now.\n");
ckerror=system("cp /share/geoip /usr/tmp");
if(ckerror==-1){printf("geoip copy failed\n");}
ckerror=system("cp /share/geoip6 /usr/tmp");
if(ckerror==-1){printf("geoip copy failed\n");}
ckerror=system("echo RunAsDaemon 1 >> /usr/tmp/torrc");
ckerror=system("echo DataDirectory /usr/tmp >> /usr/tmp/torrc");
ckerror=system("echo GeoIPFile /usr/tmp/geoip >> /usr/tmp/torrc");
ckerror=system("echo GeoIPv6File /usr/tmp/geoip6 >> /usr/tmp/torrc");
ckerror=system("echo AvoidDiskWrites 1 >> /usr/tmp/torrc");
//setup control interface
ckerror=system("echo ControlPort 9051 >> /usr/tmp/torrc");
ckerror=system("echo ControlListenAddress 192.168.1.1:9051 >> /usr/tmp/torrc");

//setup circuitry
ckerror=system("echo SOCKSPort 0.0.0.0:9048 >> /usr/tmp/torrc");
ckerror=system("echo SocksPolicy accept '*' >> /usr/tmp/torrc");
ckerror=system("echo CircuitIdleTimeout 7210 >> /usr/tmp/torrc");

ckerror=system("echo HashedControlPassword 16:0C7CE26D249899E5608AD541B9E0B02416F31BAC5358D111F5B2CE32D4 >> /usr/tmp/torrc");
 

if(ckerror==-1){printf("Operation Attempt Failed :(\n"); return -1;}else{/*NOP*/return 0; }


}

