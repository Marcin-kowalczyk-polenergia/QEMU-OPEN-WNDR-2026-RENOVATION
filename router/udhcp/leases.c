/* Modified for WNDR wired rehost, 2026-12-21. Use DHCP option 1 in both address searches. */
/* 
 * leases.c -- tools to manage DHCP leases 
 * Russ Dill <Russ.Dill@asu.edu> July 2001
 */

#include <time.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "debug.h"
#include "dhcpd.h"
#include "files.h"
#include "options.h"
#include "leases.h"
#include "arpping.h"

unsigned char blank_chaddr[] = {[0 ... 15] = 0};

/* The server address and candidate arrive in network order. The option
 * payload can be unaligned. Reject a missing, invalid or hostless mask. */
int dhcp_usable_host(u_int32_t address)
{
    struct option_set *subnet = find_option(server_config.options, DHCP_SUBNET);
    u_int32_t mask, hosts, ip, router;
    if (!subnet || subnet->data[OPT_LEN] != 4) return 0;
    memcpy(&mask, subnet->data + OPT_DATA, sizeof mask);
    mask = ntohl(mask);
    hosts = ~mask;
    if (!mask || hosts < 3 || (hosts & (hosts + 1))) return 0;
    ip = ntohl(address);
    router = ntohl(server_config.server);
    return ip != router && ((ip ^ router) & mask) == 0 &&
           (ip & hosts) != 0 && (ip & hosts) != hosts;
}

/* clear every lease out that chaddr OR yiaddr matches and is nonzero */
void clear_lease(u_int8_t *chaddr, u_int32_t yiaddr)
{
	unsigned int i, j;
	
	for (j = 0; j < 16 && !chaddr[j]; j++);
	
	for (i = 0; i < server_config.max_leases; i++)
		if ((j != 16 && !memcmp(leases[i].chaddr, chaddr, 16)) ||
		    (yiaddr && leases[i].yiaddr == yiaddr)) {
			memset(&(leases[i]), 0, sizeof(struct dhcpOfferedAddr));
		}
}


/* add a lease into the table, clearing out any old ones */
struct dhcpOfferedAddr *add_lease(u_int8_t *chaddr, u_int32_t yiaddr, unsigned long lease)
{
	struct dhcpOfferedAddr *oldest;
	
	/* clean out any old ones */
	clear_lease(chaddr, yiaddr);
		
	oldest = oldest_expired_lease();
	
	if (oldest) {
		memcpy(oldest->chaddr, chaddr, 16);
		oldest->yiaddr = yiaddr;
		oldest->expires = time(0) + lease;
	}
	
	return oldest;
}


/* true if a lease has expired */
int lease_expired(struct dhcpOfferedAddr *lease)
{
	return (lease->expires < (unsigned long) time(0));
}	


/* Find the oldest expired lease, NULL if there are no expired leases */
struct dhcpOfferedAddr *oldest_expired_lease(void)
{
	struct dhcpOfferedAddr *oldest = NULL;
	unsigned long oldest_lease = time(0);
	unsigned int i;

	
	for (i = 0; i < server_config.max_leases; i++)
		if (oldest_lease > leases[i].expires) {
			oldest_lease = leases[i].expires;
			oldest = &(leases[i]);
		}
	return oldest;
		
}


/* Find the first lease that matches chaddr, NULL if no match */
struct dhcpOfferedAddr *find_lease_by_chaddr(u_int8_t *chaddr)
{
	unsigned int i;

	for (i = 0; i < server_config.max_leases; i++)
		if (!memcmp(leases[i].chaddr, chaddr, 16)) return &(leases[i]);
	
	return NULL;
}


/* Find the first lease that matches yiaddr, NULL is no match */
struct dhcpOfferedAddr *find_lease_by_yiaddr(u_int32_t yiaddr)
{
	unsigned int i;

	for (i = 0; i < server_config.max_leases; i++)
		if (leases[i].yiaddr == yiaddr) return &(leases[i]);
	
	return NULL;
}

/*find and assignable address and check if the client hw address is a reserved address.*/
u_int32_t find_address2(int check_expired, unsigned char *chaddr)
{
	u_int32_t addr, ret;
	struct dhcpOfferedAddr *lease = NULL;		

    /* First check for reserved IP for this mac */
    addr = find_reserved_ip(chaddr);
    if (addr) {
        ret = htonl(addr);

        /* Make sure this IP is not used in network */
        if (!dhcp_usable_host(ret)) return 0;
        if (!check_ip(ret)) {
            LOG(LOG_INFO, "find_address2: found reserved ip 0x%x.\n", ret);
            ret = htonl(addr);
            return ret;
        }
    }

	addr = ntohl(server_config.start); /* addr is in host order here */
    
	for (;addr && addr <= ntohl(server_config.end); addr++) {

        LOG(LOG_INFO, "find_address2: assign ip 0x%x.\n", addr);
            if (!dhcp_usable_host(htonl(addr))) continue;
            
            /*to check if this is a reserved ip for this mac or this ip has been reserved for others*/
            //if ( !check_reserved_ip(addr, chaddr) )  //foxconn modified, wenchia, 2007/09/10
            if ( !check_reserved_ip(htonl(addr), chaddr) ) 
            {
                LOG(LOG_INFO, "find_address2: ip 0x%x has beed reserved.\n", addr);
                continue;
            }
        
        /* lease is not taken */
        ret = htonl(addr);
        if ((!(lease = find_lease_by_yiaddr(ret)) ||
        
                /* or it expired and we are checking for expired leases */
                (check_expired  && lease_expired(lease))) &&
        
                /* and it isn't on the network */
                    !check_ip(ret)) {
            return ret;
            break;
        }
	}
	return 0;
}

/* find an assignable address, it check_expired is true, we check all the expired leases as well.
 * Maybe this should try expired leases by age... */
u_int32_t find_address(int check_expired) 
{
	u_int32_t addr, ret;
	struct dhcpOfferedAddr *lease = NULL;		

	addr = ntohl(server_config.start); /* addr is in host order here */
	for (;addr && addr <= ntohl(server_config.end); addr++) {

		if (!dhcp_usable_host(htonl(addr))) continue;

		/* lease is not taken */
		ret = htonl(addr);
		if ((!(lease = find_lease_by_yiaddr(ret)) ||

		     /* or it expired and we are checking for expired leases */
		     (check_expired  && lease_expired(lease))) &&

		     /* and it isn't on the network */
	    	     !check_ip(ret)) {
			return ret;
			break;
		}
	}
	return 0;
}


/* check is an IP is taken, if it is, add it to the lease table */
int check_ip(u_int32_t addr)
{
	struct in_addr temp;
	
	if (arpping(addr, server_config.server, server_config.arp, server_config.interface) == 0) {
		temp.s_addr = addr;
	 	LOG(LOG_INFO, "%s belongs to someone, reserving it for %ld seconds", 
	 		inet_ntoa(temp), server_config.conflict_time);
        /* Any need to reserve this IP ??? */
		/* add_lease(blank_chaddr, addr, server_config.conflict_time); */
		return 1;
	} else return 0;
}

