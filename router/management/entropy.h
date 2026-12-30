/* SPDX-License-Identifier: MIT
 * One entropy source for both the LAN service and the optional libevent
 * compatibility symbols. Linux getrandom with flags 0 waits for seeding.
 * Never return partially initialized output. No userland PRNG or seed.
 */
#ifndef WNDR_ENTROPY_H
#define WNDR_ENTROPY_H
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/random.h>

static void random_bytes(void *buf, size_t remaining)
{
    unsigned char *p = buf;
    while (remaining) {
        size_t n = remaining > 256 ? 256 : remaining;
        ssize_t got = getrandom(p, n, 0);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0 || (size_t)got > n) _Exit(EXIT_FAILURE);
        p += (size_t)got;
        remaining -= (size_t)got;
    }
}
#endif
