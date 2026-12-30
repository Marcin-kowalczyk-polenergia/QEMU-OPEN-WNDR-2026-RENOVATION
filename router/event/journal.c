/* SPDX-License-Identifier: MIT
 * Short-lived child of the event source. No socket, shell or logging daemon.
 * The existing controller still reads and clears the 256-record journal. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "reference/aglog-core.h"
#include "journal.h"

#ifndef NVRAM_CLI
#define NVRAM_CLI "/rehost/bin/nvram"
#endif

struct ring {
    uint32_t magic, state, filter;
    struct ag_record row[AGLOG_COUNT];
};
typedef char check_size[(sizeof(struct ring) == 12 + 256 * 152 &&
                         sizeof(struct ag_record) == AGLOG_RECORD_BYTES) ? 1 : -1];

static int finished(pid_t child)
{
    int status;
    pid_t got;
    do got = waitpid(child, &status, 0); while (got < 0 && errno == EINTR);
    return got == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* The live setting, including edits that have not been committed, is
 * authoritative. The old journal header keeps only the low 16 bits. */
static int network_enabled(void)
{
    int fd[2];
    if (pipe2(fd, O_CLOEXEC)) return 0;
    pid_t pid = fork();
    if (pid == 0) {
        char *const argv[] = {NVRAM_CLI, "get", "log_filter", NULL};
        char *const env[] = {"PATH=/rehost/bin:/bin:/sbin:/usr/bin:/usr/sbin", "LC_ALL=C", NULL};
        alarm(2);
        if (dup2(fd[1], STDOUT_FILENO) < 0) _exit(1);
        execve(NVRAM_CLI, argv, env);
        _exit(1);
    }
    close(fd[1]);
    char buf[64];
    size_t n = 0;
    ssize_t got = -1;
    while (pid > 0 && n < sizeof buf) {
        got = read(fd[0], buf + n, sizeof buf - n);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) break;
        n += got;
    }
    close(fd[0]);
    if (pid < 0 || !finished(pid) || got != 0 || !n) return 0;
    if (buf[n-1] == '\n') --n;
    buf[n] = 0;
    if (!n || strspn(buf, "0123456789") != n) return 0;
    errno = 0;
    char *end;
    unsigned long mask = strtoul(buf, &end, 0); /* same numeric base as ash */
    return !errno && !*end && mask <= UINT32_MAX && (mask & 8);
}

static int append(const char *text)
{
    time_t stamp = time(NULL);
    if (stamp <= 0 || stamp > INT32_MAX) return 0;
    struct ag_record row;
    memset(&row, 0, sizeof row);
    row.timestamp = (unsigned)stamp;
    unsigned i;
    for (i = 0; i < AGLOG_TEXT_MAX && text[i]; i++) {
        unsigned char c = (unsigned char)text[i];
        row.text[i] = c >= 32 && c < 127 && c != '<' && c != '>' && c != '&' ? (char)c : '?';
    }
    if (!i) return 1;
    if (text[i]) memcpy(row.text + i - 3, "...", 3);
    int fd = open(AGLOG_STORE, O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK, 0600);
    if (fd < 0) return 0;
    struct stat st;
    int ok = 0;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || flock(fd, LOCK_EX)) goto done;
    off_t size = lseek(fd, 0, SEEK_END);
    if (size == 0) {
        if (ftruncate(fd, sizeof(struct ring))) goto done;
    } else if (size != (off_t)sizeof(struct ring)) goto done;

    struct ring *j = mmap(NULL, sizeof *j, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);
    if (j == MAP_FAILED) goto done;
    if (!j->magic) {
        memset(j, 0, sizeof *j);
        j->filter = 65535;
        __sync_synchronize();
        j->magic = 0x41474c31u;
    }
    unsigned count = j->state & 511u, pos = (j->state >> 9) & 255u;
    if (j->magic == 0x41474c31u && count <= AGLOG_COUNT && !(j->state >> 17)) {
        j->row[pos] = row;
        __sync_synchronize();
        if (count < AGLOG_COUNT) count++;
        j->state = (((pos + 1u) & 255u) << 9) | count;
        ok = 1;
    }
    munmap(j, sizeof *j);
done:
    close(fd);
    return ok;
}

/* Keep the existing three-second limit and isolate disk or journal errors
 * from DHCP, WAN status and the sign-in response. No inherited service fds. */
static int post(const char *text, int network)
{
    if (!text || !*text) return 1;
    pid_t pid = fork();
    if (pid < 0) return 0;
    if (pid) return finished(pid);
    sigset_t empty;
    sigemptyset(&empty);
    if (signal(SIGALRM, SIG_DFL) == SIG_ERR || signal(SIGTERM, SIG_DFL) == SIG_ERR ||
        signal(SIGUSR1, SIG_DFL) == SIG_ERR || sigprocmask(SIG_SETMASK, &empty, NULL)) _exit(1);
    alarm(3);
    int nullfd = open("/dev/null", O_RDWR);
    if (nullfd < 0) _exit(1);
    for (int i = 0; i < 3; i++)
        if (dup2(nullfd, i) < 0) _exit(1);
#ifdef SYS_close_range
    if (syscall(SYS_close_range, 3U, ~0U, 0U) < 0)
#endif
    {
        long limit = sysconf(_SC_OPEN_MAX);
        if (limit < 0 || limit > INT_MAX) _exit(1);
        for (int i = 3; i < limit; i++) close(i);
    }
    if (network && !network_enabled()) _exit(0);
    _exit(append(text) ? 0 : 1);
}

int journal_network(const char *text) { return post(text, 1); }
/* management_event already verified bit 2 and formatted the peer address. */
int journal_admin(const char *text) { return post(text, 0); }
