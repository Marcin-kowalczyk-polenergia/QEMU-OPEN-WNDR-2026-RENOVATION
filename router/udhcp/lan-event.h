/* SPDX-License-Identifier: MIT
 * WNDR wired rehost, 26 December 2026. Preserve the existing ACK hook.
 * A log failure must never reverse the lease decision. */
#include "journal.h"
static void wndr_ack_log(char *line)
{
    (void)journal_network(line);
}
