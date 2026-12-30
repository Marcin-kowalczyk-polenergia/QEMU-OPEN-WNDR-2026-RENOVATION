/* SPDX-License-Identifier: MIT
 * Local RPC program database for the 2014 MIPS restoration, 2026-12-29.
 * This module performs local file I/O only. The RPC transport is separate.
 */
#define __FORCE_GLIBC
#include <features.h>
#include <rpc/netdb.h>
#include <bits/uClibc_mutex.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

libc_hidden_proto(fopen)
libc_hidden_proto(fclose)
libc_hidden_proto(fgets)
libc_hidden_proto(rewind)
libc_hidden_proto(strlen)
libc_hidden_proto(strcmp)
libc_hidden_proto(memcpy)
libc_hidden_proto(setrpcent)
libc_hidden_proto(endrpcent)
libc_hidden_proto(getrpcent)
libc_hidden_proto(getrpcbyname)
libc_hidden_proto(getrpcbynumber)

enum query { NEXT, NAME, NUMBER };
enum { ALIASES = 34 };
struct item {
    struct rpcent data;
    char *alias[ALIASES + 1];
    char line[BUFSIZ + 1];
};

static struct item *entry;
static FILE *listing;
static int keep_file;
__UCLIBC_MUTEX_STATIC(cursor_lock, PTHREAD_MUTEX_INITIALIZER);

static void position_file(int reset)
{
    if (!listing)
        listing = fopen("/etc/rpc", "r");
    else if (reset)
        rewind(listing);
}

static void release_file(void)
{
    if (listing && !keep_file) {
        fclose(listing);
        listing = NULL;
    }
}

void setrpcent(int keep)
{
    __UCLIBC_MUTEX_LOCK(cursor_lock);
    if (keep)
        keep_file = 1;
    position_file(1);
    __UCLIBC_MUTEX_UNLOCK(cursor_lock);
}
libc_hidden_def(setrpcent)

void endrpcent(void)
{
    __UCLIBC_MUTEX_LOCK(cursor_lock);
    release_file();
    __UCLIBC_MUTEX_UNLOCK(cursor_lock);
}
libc_hidden_def(endrpcent)

/* Delimit fields in place. A hash starts a comment, including after a name. */
static char *word(char **rest)
{
    char *p = *rest;
    char *first;
    while (*p == ' ' || *p == '\t')
        ++p;
    first = p;
    while (*p && *p != '#' && *p != ' ' && *p != '\t' &&
           *p != '\n' && *p != '\r')
        ++p;
    *rest = p + (*p == ' ' || *p == '\t');
    *p = 0;
    return first == p ? NULL : first;
}

static int decode(struct item *out)
{
    char *tail = out->line;
    char *label = word(&tail);
    char *digits = word(&tail);
    unsigned int value = 0;
    int count = 0;
    if (!label || !digits)
        return 0;
    while (*digits) {
        unsigned int next = (unsigned char)*digits++ - '0';
        if (next > 9 || value > (UINT_MAX - next) / 10)
            return 0;
        value = value * 10 + next;
    }
    out->data.r_name = label;
    out->data.r_number = (int)value;
    out->data.r_aliases = out->alias;
    while (count < ALIASES && (out->alias[count] = word(&tail)) != NULL)
        ++count;
    out->alias[count] = NULL;
    return 1;
}

static int matches(enum query kind, const char *name, int program)
{
    int i;
    if (kind == NEXT) return 1;
    if (kind == NUMBER) return program == entry->data.r_number;
    if (!strcmp(entry->data.r_name, name)) return 1;
    for (i = 0; entry->alias[i]; ++i)
        if (!strcmp(entry->alias[i], name)) return 1;
    return 0;
}

/* The historical cursor advances on a successful name lookup and resets
 * after a numeric lookup, except when the caller selected stay-open. */
static struct rpcent *find_entry(enum query kind, const char *name, int program)
{
    struct rpcent *found = NULL;
    size_t n;
    if (!entry)
        entry = malloc(sizeof(*entry));
    if (!entry) return NULL;
    position_file(kind != NEXT);
    if (!listing) return NULL;
    while (fgets(entry->line, sizeof(entry->line), listing)) {
        n = strlen(entry->line);
        if (!n) continue;
        if (n == BUFSIZ && entry->line[n-1] != '\n') {
            do {
                if (!fgets(entry->line, sizeof(entry->line), listing)) break;
                n = strlen(entry->line);
            } while (n && entry->line[n-1] != '\n');
            continue;
        }
        if (decode(entry) && matches(kind, name, program)) {
            found = &entry->data;
            break;
        }
    }
    if (kind == NUMBER || (kind == NAME && !found))
        release_file();
    return found;
}

static struct rpcent *shared(enum query q, const char *s, int n)
{
    struct rpcent *value;
    __UCLIBC_MUTEX_LOCK(cursor_lock);
    value = find_entry(q, s, n);
    __UCLIBC_MUTEX_UNLOCK(cursor_lock);
    return value;
}

struct rpcent *getrpcent(void) { return shared(NEXT, NULL, 0); }
libc_hidden_def(getrpcent)
struct rpcent *getrpcbyname(const char *s) { return shared(NAME, s, 0); }
libc_hidden_def(getrpcbyname)
struct rpcent *getrpcbynumber(int n) { return shared(NUMBER, NULL, n); }
libc_hidden_def(getrpcbynumber)

#ifdef __UCLIBC_HAS_REENTRANT_RPC__
/* Place the pointer list on a native boundary even for a byte buffer.
 * Measure everything before writing to either caller-owned area. */
static int copy_out(struct rpcent *to, char *area, size_t capacity)
{
    size_t skip = (-(uintptr_t)area) & (sizeof(char *) - 1);
    size_t bytes = strlen(entry->data.r_name) + 1;
    size_t pointers, count = 0, index;
    char *target;
    while (entry->alias[count]) {
        bytes += strlen(entry->alias[count]) + 1;
        ++count;
    }
    pointers = (count + 1) * sizeof(char *);
    if (skip + pointers + bytes > capacity)
        return ERANGE;
    to->r_aliases = (char **)(area + skip);
    to->r_number = entry->data.r_number;
    target = area + skip + pointers;
    for (index = 0; index < count; ++index) {
        size_t length = strlen(entry->alias[index]) + 1;
        to->r_aliases[index] = memcpy(target, entry->alias[index], length);
        target += length;
    }
    to->r_aliases[count] = NULL;
    to->r_name = memcpy(target, entry->data.r_name, strlen(entry->data.r_name) + 1);
    return 0;
}

static int lookup(enum query q, const char *name, int n, struct rpcent *to,
                  char *area, size_t length, struct rpcent **answer)
{
    int status;
    __UCLIBC_MUTEX_LOCK(cursor_lock);
    status = find_entry(q, name, n) ? copy_out(to, area, length) : ENOENT;
    *answer = status ? NULL : to;
    __UCLIBC_MUTEX_UNLOCK(cursor_lock);
    return status;
}

int getrpcent_r(struct rpcent *to, char *p, size_t n, struct rpcent **result)
{
    return lookup(NEXT, NULL, 0, to, p, n, result);
}

int getrpcbyname_r(const char *name, struct rpcent *to, char *p, size_t n,
                   struct rpcent **result)
{
    return lookup(NAME, name, 0, to, p, n, result);
}

int getrpcbynumber_r(int number, struct rpcent *to, char *p, size_t n,
                     struct rpcent **result)
{
    return lookup(NUMBER, NULL, number, to, p, n, result);
}
#endif
