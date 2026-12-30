/* SPDX-License-Identifier: MIT */
/* Linux, MIPS o32, 29 December 2026. This runtime lacks getifaddrs.
 * Keep the wired image's fixed-size IPv4 requests and caller-specific
 * preferences. Address and flag ioctls use the same union. Always pass a
 * copy for flag queries so the original address survives. */
#ifndef WNDR_RPC_IF_H
#define WNDR_RPC_IF_H 1

static inline int
rpc_interfaces (int fd, struct ifreq *items, size_t capacity)
{
  struct ifconf list;
  list.ifc_len = capacity;
  list.ifc_req = items;
  if (ioctl (fd, SIOCGIFCONF, &list) < 0 ||
      list.ifc_len < 0 || (size_t) list.ifc_len > capacity)
    return -1;
  return list.ifc_len / sizeof (*items);
}

static inline int
rpc_flags (int fd, const struct ifreq *row)
{
  struct ifreq query = *row;
  if (ioctl (fd, SIOCGIFFLAGS, &query) < 0)
    return -1;
  return (unsigned short) query.ifr_flags;
}

#ifdef RPC_CHOOSE_ADDRESS
/* The local port mapper prefers loopback. get_myaddress prefers a
 * non-loopback address. Both try the other class if necessary. */
static int
rpc_choose_address (struct sockaddr_in *out, int local, const char *label)
{
  struct ifreq rows[BUFSIZ / sizeof (struct ifreq)];
  int fd = socket (AF_INET, SOCK_DGRAM, 0);
  if (fd < 0)
    goto failure;
  int count = rpc_interfaces (fd, rows, sizeof rows);
  if (count < 0)
    goto failure;
  for (int pass = 0; pass < 2; ++pass)
    for (int i = 0; i < count; ++i)
      {
        int flags = rpc_flags (fd, &rows[i]);
        if (flags < 0)
          goto failure;
        if (!(flags & IFF_UP) || rows[i].ifr_addr.sa_family != AF_INET)
          continue;
        if (!pass && !!(flags & IFF_LOOPBACK) != local)
          continue;
        *out = *(struct sockaddr_in *) &rows[i].ifr_addr;
        out->sin_port = htons (PMAPPORT);
        close (fd);
        return 1;
      }
  close (fd);
  return 0;
failure:
  perror (label);
  if (fd >= 0)
    close (fd);
  exit (1);
}
#endif
#endif
