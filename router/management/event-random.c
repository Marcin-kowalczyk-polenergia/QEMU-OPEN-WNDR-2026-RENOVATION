/* SPDX-License-Identifier: MIT
 * Some precompiled libevent archives reference glibc 2.36 interfaces.
 * Build only the missing interface(s), as checked by the target linker.
 */
#define _GNU_SOURCE
#if defined(WNDR_NEED_ARC4RANDOM) || defined(WNDR_NEED_ARC4RANDOM_BUF)
#include "entropy.h"
#endif

#ifdef WNDR_NEED_ARC4RANDOM
uint32_t arc4random(void)
{
    uint32_t word;
    random_bytes(&word, sizeof word);
    return word;
}
#endif

#ifdef WNDR_NEED_ARC4RANDOM_BUF
void arc4random_buf(void *buf, size_t n)
{
    random_bytes(buf, n);
}
#endif
