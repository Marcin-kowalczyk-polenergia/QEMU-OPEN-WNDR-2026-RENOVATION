/*
 * Minimal MIPS/uClibc platform adapter: a real controlling serial terminal
 * and the guest Linux reboot and power-off calls. No host reset or fake uptime.
 */
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/reboot.h>
#include <unistd.h>
#include <stdio.h>

#ifndef SERIAL_TTY
#define SERIAL_TTY "/dev/ttyS0"
#endif

static int fail(const char *what)
{
    perror(what);
    return 1;
}

static int console(char **env)
{
    int fd;
    char *args[] = { "sh", "-i", 0 };

    /* PID 1 launches us asynchronously, so we must not inherit its
     * session or the shell's ignored interactive signals. */
    if (setsid() < 0)
        return fail("serial setsid");
    fd = open(SERIAL_TTY, O_RDWR);
    if (fd < 0)
        return fail("serial open");
    if (dup2(fd, 0) < 0 || dup2(fd, 1) < 0 || dup2(fd, 2) < 0)
        return fail("serial dup2");
    if (fd > 2)
        close(fd);

    if (tcgetpgrp(0) != getpgrp()) {
        static const char message[] = "Serial controlling terminal not acquired\n";
        write(2, message, sizeof(message) - 1);
        return 1;
    }
    signal(SIGINT, SIG_DFL);
    signal(SIGQUIT, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    signal(SIGTSTP, SIG_DFL);
    signal(SIGTTIN, SIG_DFL);
    signal(SIGTTOU, SIG_DFL);
    execve("/bin/sh", args, env);
    return fail("serial exec");
}

int main(int argc, char **argv, char **env)
{
    if (argc != 2)
        return 2;
    if (!strcmp(argv[1], "console"))
        return console(env);
    if (!strcmp(argv[1], "reboot") || !strcmp(argv[1], "poweroff")) {
#if defined(__mips__)
        /* PID 1 completes its normal unmount before this call. */
        const int stop = !strcmp(argv[1], "poweroff");
        if (getppid() != 1)
            return 2;
        sync();
        if (reboot(stop ? RB_POWER_OFF : RB_AUTOBOOT) < 0)
            return fail(stop ? "guest poweroff" : "guest reboot");
#endif
        return 1;
    }
    return 2;
}
