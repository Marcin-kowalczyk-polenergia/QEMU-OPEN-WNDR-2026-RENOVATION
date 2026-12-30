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
/* 2026 port of ej_wan_lease (shared/broadcom.c 791-822). The guest
 * has one validated WAN and its expiry uses uptime, not Unix time.
 * Call after taking a consistent lease/NVRAM snapshot. */
#include "clock.h"
static void bcm_wan_lease(FILE *out,const char *proto,int have,long expires,long duration) {
    const char *label="N/A";
    unsigned now=0,cs=0;
    fputs(",\"lease_age_clock\":",out);
    if (!strcmp(proto,"dhcp")) {
        char line[256];
        FILE *f=fopen(STATE_ROOT "/proc/uptime","r");
        int ok=f && fgets(line,sizeof line,f) && bcm_uptime(line,&now,&cs);
        if (f) fclose(f);
        if (!have || (ok && expires<=(long)now)) label="Expired";
        else if (ok && duration>0 && duration<=expires && expires-duration<=(long)now) {
            unsigned left=(unsigned)(expires-now);
            fprintf(out,"\"%s\",\"lease_left_clock\":",reltime_short((unsigned)duration-left));
            fprintf(out,"\"%s\",\"lease_label\":\"%s\"",reltime_short(left),reltime(left));
            return;
        }
    }
    fprintf(out,"null,\"lease_left_clock\":null,\"lease_label\":\"%s\"",label);
}
