/* SPDX-License-Identifier: MIT
 * RFC 2131 section 4.1. The original acquisition loop uses whole seconds.
 * random_xid() has seeded rand() before the first packet of each transaction.
 * Keep renew/rebind, intentional release and DHCP server policy separate.
 */
#ifndef WNDR_ACQUISITION_H
#define WNDR_ACQUISITION_H
static unsigned acquisition_wait(unsigned step, unsigned sample)
{
    if (step >= 4) return 63u + sample % 2u;
    return (4u << step) - 1u + sample % 3u;
}
#endif
