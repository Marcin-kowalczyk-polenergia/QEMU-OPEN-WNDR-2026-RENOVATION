/*
 * The HTTP responder returns the source address seen on the TCP socket.
 * It serves only GET /peer and writes the observed address to the console.
 * The probe subcommand talks to two fixed ports on the isolated router.
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

static struct sockaddr_in endpoint(const char *ip, int port) {
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = inet_addr(ip);
    return a;
}
static void timeout(int fd) {
    struct timeval t = { 3, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
}
static int send_all(int fd, const char *data, size_t n) {
    while (n > 0) {
        ssize_t sent = send(fd, data, n, 0);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) return -1;
        data += sent;
        n -= sent;
    }
    return 0;
}
static int listen_http(const char *address) {
    int one=1, s=socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a=endpoint(address, 8080);
    if (s < 0) return 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(s,(struct sockaddr *)&a,sizeof a)<0 || listen(s,8)<0) {
        perror("listen"); return 1;
    }
    while (1) {
        struct sockaddr_in src;
        socklen_t sl=sizeof src;
        int c=accept(s,(struct sockaddr *)&src,&sl);
        if (c<0) { if (errno==EINTR) continue; return 1; }
        timeout(c);
        char req[2049], reply[320], ip[INET_ADDRSTRLEN];
        size_t used=0;
        req[0]=0;
        while (used < sizeof req - 1 && !strstr(req,"\r\n\r\n")) {
            ssize_t k=recv(c,req+used,sizeof req-1-used,0);
            if (k<=0) break;
            used+=k; req[used]=0;
        }
        if (!strncmp(req,"GET /peer HTTP/1.",17) && strstr(req,"\r\n\r\n") &&
            inet_ntop(AF_INET,&src.sin_addr,ip,sizeof ip)) {
            int n=snprintf(reply,sizeof reply,"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: %u\r\n\r\n%s\n",(unsigned)strlen(ip)+1,ip);
            if (n>0 && n<(int)sizeof reply && !send_all(c,reply,(size_t)n)) {
                printf("GET /peer   observed source %s\n",ip); fflush(stdout);
            }
        }
        close(c);
    }
}
static int check(int port) {
    int s=socket(AF_INET,SOCK_STREAM,0);
    struct sockaddr_in a=endpoint("192.168.1.1",port);
    if (s<0) return 2;
    timeout(s);
    if (connect(s,(struct sockaddr *)&a,sizeof a)<0)
        return errno==ECONNREFUSED ? 1 : 2;
    if (port==9048) {
        unsigned char reply[2];
        /* Offer SOCKS5 no-auth, then close. No destination is requested. */
        if (send_all(s,"\x05\x01\x00",3) || recv(s,reply,2,MSG_WAITALL)!=2 ||
            reply[0]!=5 || reply[1]!=0) return 2;
    }
    close(s);
    return 0;
}
int main(int argc, char **argv) {
    signal(SIGPIPE,SIG_IGN);
    if (argc==2 && !strcmp(argv[1],"first")) return listen_http("10.12.0.20");
    if (argc==2 && !strcmp(argv[1],"middle")) return listen_http("10.23.0.20");
    if (argc==2 && !strcmp(argv[1],"serve")) return listen_http("172.20.8.20");
    if (argc==2 && !strcmp(argv[1],"origin")) return listen_http("10.30.0.10");
    if (argc==2 && !strcmp(argv[1],"socks")) return check(9048);
    if (argc==2 && !strcmp(argv[1],"http")) return check(9049);
    return 2;
}
