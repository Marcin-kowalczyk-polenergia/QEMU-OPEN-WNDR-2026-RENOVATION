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
/* 2026 panel adapter. Only the two retained, read-only callbacks are
 * included. No vendor headers or generic template interpreter. */
#include "clock.h"
#include <sys/utsname.h>
#include <stddef.h>
#include <time.h>
#include "lease.inc"
_Static_assert(sizeof(struct lease_t)==88 && offsetof(struct lease_t,yiaddr)==16 &&
               offsetof(struct lease_t,expires)==20 && offsetof(struct lease_t,hostname)==24,
               "Unexpected udhcp lease layout");
#include "write.h"
static unsigned boot_s,boot_cs;
static int boot_ok;

/* File input for ej_sysuptime, shared with the numeric JSON sample. */
static char *file2str(const char *path) {
    char line[256];
    boot_ok=0;
    if (strcmp(path,"/proc/uptime") || readtext(path,line,sizeof line) ||
        !bcm_uptime(line,&boot_s,&boot_cs)) return NULL;
    char *result=strdup(line);
    boot_ok=result!=NULL;
    return result;
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "status.inc"
#pragma GCC diagnostic pop

/* Adapt ej_lan_leases to a stable on-disk snapshot. The writer stores
 * seconds left at its last flush, or a Unix deadline in absolute mode.
 * Do not refresh it by sending a signal during an HTTP read. */
static const char *bcm_lan_lease(uint32_t expires,const char *mode,int64_t written,int64_t now) {
    if (now<0) return NULL;
    if (!strcmp(mode,"yes")) {
        if (written<0 || now<written) return NULL;
        now-=written;
    } else if (strcmp(mode,"no")) return NULL;
    if (now>=expires) return "Expired";
    return reltime((unsigned)(expires-now));
}
