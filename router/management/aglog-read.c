/* Read-only companion to the recovered 2026 aglog journal.
 * No CGI, no mutation, no arbitrary path arguments, no vendor dependency. */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "reference/aglog-core.h"

enum { HEADER = 12, SIZE = HEADER + AGLOG_COUNT * AGLOG_RECORD_BYTES };
static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 |
           (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static int fail(const char *msg) {
    fprintf(stderr, "journal: %s\n", msg);
    return 1;
}
static int journal_read(FILE *out) {
    unsigned char b[SIZE];
    int fd = open(AGLOG_STORE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        if (errno == ENOENT) { fputs("Journal not present.\n", stderr); return 3; }
        perror("journal open"); return 1;
    }
    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode)) {
        close(fd); return fail("not a regular file");
    }
    /* Writers use LOCK_EX on separately opened descriptions. Never wait
     * indefinitely in a future web request or modify the journal on read. */
    struct timespec delay = {0, 10000000};
    int locked = 0;
    for (unsigned i=0; i<20; ++i) {
        if (flock(fd, LOCK_SH | LOCK_NB) == 0) { locked=1; break; }
        if (errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR) break;
        nanosleep(&delay, NULL);
    }
    if (!locked) { close(fd); return fail("busy or lock unavailable"); }
    if (fstat(fd, &st) < 0 || st.st_size != SIZE) {
        close(fd); return fail("unexpected file size");
    }
    size_t off=0;
    while (off < sizeof b) {
        ssize_t n=read(fd, b+off, sizeof b-off);
        if(n<0 && errno==EINTR) continue;
        if(n<=0) { close(fd); return fail("incomplete read"); }
        off+=(size_t)n;
    }
    close(fd); /* coherent snapshot acquired while writer was excluded */
    uint32_t state=le32(b+4), count=state&511u, next=(state>>9)&255u;
    if (le32(b)!=0x41474c31u || (state>>17) ||
        count>AGLOG_COUNT || (count<AGLOG_COUNT && next!=count))
        return fail("invalid journal header");
    /* Validate live records before output, not stale overwritten slots. */
    for (unsigned i=0; i<count; ++i) {
        unsigned pos=(next-1u-i)&255u;
        const unsigned char *r=b+HEADER+pos*AGLOG_RECORD_BYTES;
        if (!le32(r) || le32(r)>2147483647u ||
            !memchr(r+8, 0, AGLOG_TEXT_MAX+1))
            return fail("invalid live record");
    }
    if (!count) { fputs("No recorded events.\n",out); return 0; }
    for (unsigned i=0; i<count; ++i) {
        unsigned pos=(next-1u-i)&255u;
        const unsigned char *r=b+HEADER+pos*AGLOG_RECORD_BYTES;
        time_t t=(time_t)le32(r);
        struct tm tm;
        char stamp[32];
        if (!gmtime_r(&t,&tm) || !strftime(stamp,sizeof stamp,"%Y-%m-%d %H:%M:%S UTC",&tm))
            return fail("timestamp conversion failed");
        fprintf(out,"[%s] ",stamp);
        for (unsigned j=0;j<AGLOG_TEXT_MAX && r[8+j];++j) {
            unsigned char ch=r[8+j];
            fputc(ch>=32 && ch<127 && ch!='<' && ch!='>' && ch!='&' ? ch : '?',out);
        }
        fputc('\n',out);
    }
    return ferror(out)?1:0;
}
