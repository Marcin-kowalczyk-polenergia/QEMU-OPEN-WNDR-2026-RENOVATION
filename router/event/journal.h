/* SPDX-License-Identifier: MIT
 * Internal event writers. Call only from the original single-threaded producers. */
#ifndef WNDR_JOURNAL_H
#define WNDR_JOURNAL_H
int journal_network(const char *text);
int journal_admin(const char *text);
#endif
