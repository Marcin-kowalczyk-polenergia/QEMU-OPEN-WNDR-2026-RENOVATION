/* SPDX-License-Identifier: MIT
 * PID 1 starts each foreground service independently. Use the live bridge,
 * including its prefix length, even after a LAN change or settings restore.
 */
#include <grp.h>
#include <sys/prctl.h>

static int proxy_config(const char *net, unsigned prefix)
{
    /* A root-owned file on the RAM filesystem. Privoxy may reread it. */
    const char *path = "/etc/privoxy/config";
    int fd = open(path, O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC, 0644);
    if (fd < 0) return 0;
    int ok = !fchmod(fd, 0644) && dprintf(fd,
        "confdir /etc/privoxy\n"
        "actionsfile router.action\n"
        "allow-cgi-request-crunching 1\n"
        "listen-address %s:9049\n"
        "permit-access %s/%u\n"
        "forward-socks5 / 127.0.0.1:9048 .\n"
        "enable-remote-toggle 0\n"
        "enable-edit-actions 0\n"
        "enable-remote-http-toggle 0\n"
        "connection-sharing 0\n"
        "keep-alive-timeout 0\n"
        "max-client-connections 64\n"
        "socket-timeout 60\n",
        lan_now.address, net, prefix) > 0;
    return close(fd) == 0 && ok;
}

static int proxy_start(const char *role)
{
    int tor = !strcmp(role, "tor");
    uid_t id = tor ? TOR_UID : PROXY_UID;
    char net[16], endpoint[32], policy[96];
    unsigned prefix = __builtin_popcount(lan_now.mask);
    if (getppid() != 1 || (!tor && strcmp(role, "privoxy")) ||
        access(PROXY_REQUEST, F_OK) || !lan_text(lan_now.ip & lan_now.mask, net))
        return 1;
    if (tor) {
        struct stat st;
        if (mkdir(TOR_DIR, 0700) == 0) {
            if (chown(TOR_DIR, id, id)) return 1;
        }
        if (lstat(TOR_DIR, &st) || !S_ISDIR(st.st_mode) ||
            st.st_uid != id || (st.st_mode & 077)) return 1;
        snprintf(endpoint, sizeof endpoint, "%s:9048", lan_now.address);
        snprintf(policy, sizeof policy, "accept 127.0.0.1/32,accept %s/%u,reject *",
                 net, prefix);
    } else if (!proxy_config(net, prefix)) {
        return 1;
    }

    /* Give each service a separate process group and no inherited credentials. */
    if (chdir("/") || setsid() < 0 || setgroups(0, NULL) ||
        setgid(id) || setuid(id) || prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) {
        perror("proxy startup");
        return 1;
    }
    char *env[] = {"PATH=/usr/bin:/bin", "LC_ALL=C", NULL};
    if (tor) {
        char *argv[] = {"tor", "--hush", "-f", "/etc/tor/torrc", "--SocksPort", "127.0.0.1:9048",
                        "--SocksPort", endpoint, "--SocksPolicy", policy, NULL};
        execve("/usr/sbin/tor", argv, env);
    } else {
        char *argv[] = {"privoxy", "--no-daemon", "/etc/privoxy/config", NULL};
        execve("/usr/sbin/privoxy", argv, env);
    }
    perror(role);
    return 1;
}
