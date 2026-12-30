/*
 * Broadcom Home Gateway Reference Design
 * Web Page Configuration Support Routines
 *
 * Copyright (C) 2010, Broadcom Corporation. All Rights Reserved.
 * 
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 * 
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
 * SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION
 * OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN
 * CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 * $Id: broadcom.c 245445 2011-03-10 02:04:28Z rnuti $
 */
/* 2026 adapter. Each worker is a one-request CGI. Consume each returned
 * static string before reusing its formatter. The 2014 inputs use 32-bit
 * unsigned seconds. The longest possible day count is 49710. */
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
_Static_assert(UINT_MAX == 4294967295U, "Broadcom clock input width");
#include "time.inc"

/* Linux /proc/uptime uses boot seconds with two decimal places. Restrict
 * the first field before passing it to the old signed atoi callback. */
static int bcm_uptime(const char *s, unsigned *seconds, unsigned *frac) {
    unsigned v=0;
    if (*s<'0' || *s>'9') return 0;
    while (*s>='0' && *s<='9') {
        unsigned digit=(unsigned)(*s++-'0');
        if (v>((unsigned)INT_MAX-digit)/10) return 0;
        v=v*10+digit;
    }
    if (*s!='.' || s[1]<'0' || s[1]>'9' || s[2]<'0' || s[2]>'9' ||
        (s[3] && s[3]!=' ' && s[3]!='\t' && s[3]!='\n')) return 0;
    *seconds=v;
    *frac=(unsigned)((s[1]-'0')*10+s[2]-'0');
    return 1;
}
