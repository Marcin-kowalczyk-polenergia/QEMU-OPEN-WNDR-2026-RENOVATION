/*
 * ntpclient.c - NTP client
 *
 * Copyright 1997, 1999, 2000  Larry Doolittle  <larry@doolittle.boa.org>
 * Last hack: 2 December, 2000
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License (Version 2,
 *  June 1991) as published by the Free Software Foundation.  At the
 *  time of writing, that license was published by the FSF with the URL
 *  http://www.gnu.org/copyleft/gpl.html, and is incorporated herein by
 *  reference.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  Possible future improvements:
 *      - Double check that the originate timestamp in the received packet
 *        corresponds to what we sent.
 *      - Verify that the return packet came from the host we think
 *        we're talking to.  Not necessarily useful since UDP packets
 *        are so easy to forge.
 *      - Complete phase locking code.
 *      - Write more documentation  :-(
 *
 *  Compile with -D_PRECISION_SIOCGSTAMP if your machine really has it.
 *  There are patches floating around to add this to Linux, but
 *  usually you only get an answer to the nearest jiffy.
 *  Hint for Linux hacker wannabes: look at the usage of get_fast_time()
 *  in net/core/dev.c, and its definition in kernel/time.c .
 *
 *  If the compile gives you any flak, check below in the section
 *  labelled "XXXX fixme - non-automatic build configuration".
 */

/*
 * SPDX-License-Identifier: GPL-2.0-only
 * Changed 28 December 2026 by the WNDR wired restoration contributors.
 * Adapt Larry Doolittle's 2000_345 client for the wired 2014 command line.
 * Handle a list of servers, use a per-server retry budget, check the
 * reply before accepting it, and keep the original optional clock step.
 * The router has no phase-locking loop or replay engine. Their option
 * letters remain accepted.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <time.h>
#include <sys/time.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>

#define JAN_1970        0x83aa7e80      /* 2208988800 1970 - 1900 in seconds */
#define NTP_PORT (123)

/* How to multiply by 4294.967296 quickly (and not quite exactly)
 * without using floating point or greater than 32-bit integers.
 * If you want to fix the last 12 microseconds of error, add in
 * (2911*(x))>>28)
 */
#define NTPFRAC(x) ( 4294*(x) + ( (1981*(x))>>11 ) )

/* The reverse of the above, needed if we want to set our microsecond
 * clock (via settimeofday) based on the incoming time in NTP format.
 * Basically exact.
 */
#define USEC(x) ( ( (x) >> 12 ) - 759 * ( ( ( (x) >> 10 ) + 32768 ) >> 16 ) )

static int debug;
static int set_clock;
static unsigned char request_id[8];

static void send_packet(int usd)
{
	uint32_t data[12];
	struct timeval now;
#define LI 0
#define VN 3
#define MODE 3
#define STRATUM 0
#define POLL 4
#define PREC -6

	if (debug) fprintf(stderr,"Sending ...\n");
	if (sizeof(data) != 48) {
		fprintf(stderr,"size error\n");
		return;
	}
	bzero(data,sizeof(data));
	data[0] = htonl (
		( LI << 30 ) | ( VN << 27 ) | ( MODE << 24 ) |
		( STRATUM << 16) | ( POLL << 8 ) | ( PREC & 0xff ) );
	data[1] = htonl(1<<16);  /* Root Delay (seconds) */
	data[2] = htonl(1<<16);  /* Root Dispersion (seconds) */
	gettimeofday(&now,NULL);
	data[10] = htonl(now.tv_sec + JAN_1970); /* Transmit Timestamp coarse */
	data[11] = htonl(NTPFRAC((uint32_t)now.tv_usec));  /* Transmit Timestamp fine   */
	memcpy(request_id, &data[10], sizeof request_id);
	if (send(usd, data, sizeof data, 0) < 0) {
		perror("send");
		exit(1);
	}
}

static void accept_reply(const unsigned char *reply, int length,
                         const struct sockaddr_in *from)
{
	uint32_t seconds, fraction;
	if (debug) {
		const struct sockaddr_in *sa_in = from;
		printf("packet of length %d received\n",length);
		if (from->sin_family==AF_INET) {
			printf("Source: INET Port %d host %s\n",
				ntohs(sa_in->sin_port),inet_ntoa(sa_in->sin_addr));
		} else {
			printf("Source: Address family %d\n",from->sin_family);
		}
	}

	/* Check the eight network-order bytes as sent, without conversion. */
	if (reply[1] == 0) {
		if (debug) puts("NTP server reported stratum zero.");
		exit(2);
	}
	if ((reply[0] & 7) != 4 ||
	    memcmp(reply + 24, request_id, sizeof request_id) != 0) {
		if (debug) puts("Unexpected NTP reply.");
		exit(1);
	}
	memcpy(&seconds, reply + 40, sizeof seconds);
	memcpy(&fraction, reply + 44, sizeof fraction);
	if ((seconds | fraction) == 0) {
		if (debug) puts("Missing transmit time in NTP reply.");
		exit(1);
	}
	if (set_clock) {
		struct timeval tv_set;
		/* it would be even better to subtract half the slop */
		tv_set.tv_sec  = ntohl(seconds) - JAN_1970;
		/* divide the fraction by 4294.967296 */
		tv_set.tv_usec = USEC(ntohl(fraction));
		if (settimeofday(&tv_set,NULL)<0) {
			perror("settimeofday");
			exit(1);
		}
		if (debug) {
			printf("set time to %llu.%.6llu\n",
			       (unsigned long long)tv_set.tv_sec,
			       (unsigned long long)tv_set.tv_usec);
		}
	}
}

static void stuff_net_addr(struct in_addr *p, char *hostname)
{
	struct hostent *ntpserver;
	ntpserver=gethostbyname(hostname);
	if (ntpserver == NULL) {
		herror(hostname);
		exit(1);
	}
	if (ntpserver->h_length != 4) {
		fprintf(stderr,"oops %d\n",ntpserver->h_length);
		exit(1);
	}
	memcpy(&(p->s_addr),ntpserver->h_addr_list[0],4);
}

static void setup_receive(int usd, unsigned int interface, short port)
{
	struct sockaddr_in sa_rcvr;
	bzero((char *) &sa_rcvr, sizeof(sa_rcvr));
	sa_rcvr.sin_family=AF_INET;
	sa_rcvr.sin_addr.s_addr=htonl(interface);
	sa_rcvr.sin_port=htons(port);
	if(bind(usd,(struct sockaddr *) &sa_rcvr,sizeof(sa_rcvr)) == -1) {
		fprintf(stderr,"could not bind to udp port %d\n",port);
		perror("bind");
		exit(1);
	}
}

static void setup_transmit(int usd, char *host, short port)
{
	struct sockaddr_in sa_dest;
	bzero((char *) &sa_dest, sizeof(sa_dest));
	sa_dest.sin_family=AF_INET;
	stuff_net_addr(&(sa_dest.sin_addr),host);
	sa_dest.sin_port=htons(port);
	if (connect(usd,(struct sockaddr *)&sa_dest,sizeof(sa_dest))==-1)
		{perror("connect");exit(1);}
}


/* With -c 0 the original client repeats until a response arrives. */
static int contact(int fd, int count, int seconds)
{
	unsigned char packet[1500];
	struct sockaddr_in from;
	if (debug) puts("Listening...");
	for (int n = 0; count == 0 || n < count; ) {
		fd_set watch;
		struct timeval timeout = { seconds, 0 };
		socklen_t size = sizeof from;
		int ready, length;

		send_packet(fd);
		if (count) ++n;
		do {
			FD_ZERO(&watch);
			FD_SET(fd, &watch);
			ready = select(fd + 1, &watch, NULL, NULL, &timeout);
		} while (ready < 0 && errno == EINTR);
		if (ready == 0) continue;
		if (ready < 0) {
			perror("select");
			return 1;
		}
		length = recvfrom(fd, packet, sizeof packet, 0,
		                  (struct sockaddr *)&from, &size);
		if (length < 0) {
			perror("recvfrom");
			continue;
		}
		if (length < 48 || (size_t)length == sizeof packet) continue;
		accept_reply(packet, length, &from);
		return 0;
	}
	return 1;
}

static void usage(char *argv0)
{
	fprintf(stderr,
	"Usage: %s [-c count] [-d] -h hostname [-i interval] [-l]\n"
	"\t[-p port] [-r] [-s] \n",
	argv0);
}

int main(int argc, char *argv[]) {
	int c;
	/* These parameters are settable from the command line
	   the initializations here provide default behavior */
	short int udp_local_port=0;   /* default of 0 means kernel chooses */
	int cycle_time=3;           /* seconds */
	int probe_count=0;            /* default of 0 means loop forever */
	int live=0;
	char *hostname=NULL;          /* must be set */
	char *state, *host;

	for (;;) {
		c = getopt( argc, argv, "c:dh:i:lp:rs");
		if (c == EOF) break;
		switch (c) {
			case 'c':
				probe_count = atoi(optarg);
				break;
			case 'd':
				++debug;
				break;
			case 'h':
				hostname = optarg;
				break;
			case 'i':
				cycle_time = atoi(optarg);
				break;
			case 'l':
				live++;
				break;
			case 'p':
				udp_local_port = atoi(optarg);
				break;
			case 'r':
				/* No replay engine in the wired client. */
				break;
			case 's':
				set_clock = 1;
				probe_count = 1;
				break;
			default:
				usage(argv[0]);
				exit(1);
		}
	}
	if (hostname == NULL) {
		usage(argv[0]);
		exit(1);
	}
	if (debug) {
		printf("Configuration:\n"
		"  -c probe_count %d\n"
		"  -d (debug)     %d\n"
		"  -h hostname    %s\n"
		"  -i interval    %d\n"
		"  -l live        %d\n"
		"  -p local_port  %d\n"
		"  -s set_clock   %d\n",
		probe_count, debug, hostname, cycle_time,
		live, udp_local_port, set_clock );
	}

	for (host = strtok_r(hostname, " \t", &state); host;
	     host = strtok_r(NULL, " \t", &state)) {
		int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		int result;
		if (fd < 0) {
			perror("socket");
			return 1;
		}
		setup_receive(fd, INADDR_ANY, udp_local_port);
		setup_transmit(fd, host, NTP_PORT);
		result = contact(fd, probe_count, cycle_time);
		close(fd);
		if (result == 0) return 0;
	}
	return 1;
}
