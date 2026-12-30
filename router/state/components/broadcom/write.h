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
/* Minimal 2026 text output for the three original read-only callbacks. */
#include <stdarg.h>
#include <string.h>
typedef char char_t;
struct bcm_text { char value[100]; };
typedef struct bcm_text *webs_t;
/* The callback supplies either a single string argument or literal text.
 * Never use text originating in the guest as a printf format. */
static int websWrite(webs_t dst,const char *pattern,...) {
    const char *text=pattern;
    if (!strcmp(pattern,"%s")) {
        va_list ap;
        va_start(ap,pattern);
        text=va_arg(ap,char *);
        va_end(ap);
    }
    size_t n=strlen(text);
    if (n>=sizeof dst->value) return -1;
    memcpy(dst->value,text,n+1);
    return (int)n;
}
