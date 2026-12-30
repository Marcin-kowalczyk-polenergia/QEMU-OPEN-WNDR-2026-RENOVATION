/*
 * Frontend command-line utility for Linux NVRAM layer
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
 *
 * $Id: main.c,v 1.12 2005/04/23 03:30:03 Exp $
 */

/* 2026. Use the existing shared service for every operation, including
 * factory fallbacks. Reject bad arguments and report storage failures. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

#include <typedefs.h>
#include <bcmnvram.h>


static void
usage(void)
{
	fprintf(stderr,
	        "usage: nvram [get name] [set name=value] "
	        "[unset name] [show|dump] [commit|save] [version] [loaddefault] ...\n");
	exit(2);
}

/* Shared store entry point used by the original Broadcom loaddefault branch. */
extern int nvram_loaddefault(void);

/* NVRAM utility */
int
main(int argc, char **argv)
{
	char *name, *value, buf[NVRAM_SPACE];
	int size;

	/* Only the first verb selects the local operator interface. The
	 * controller verifies the foreground UART and UID for itself. */
	if (argc >= 2 && !strcmp(argv[1], "panel")) {
		char *const env[] = {"PATH=/rehost/bin:/bin:/sbin:/usr/bin:/usr/sbin",
		                     "LC_ALL=C", NULL};
		argv[0] = "router-control";
		execve("/router/bin/router-control", argv, env);
		perror("nvram panel");
		return 1;
	}

	/* Skip program name */
	--argc;
	++argv;

	if (!*argv)
		usage();
	if (nvram_init(NULL)) return 1;

	/* Process the arguments */
	for (; *argv; ++argv) {
		if (!strcmp(*argv, "get")) {
			if (!*++argv || !**argv) usage();
			{
				if ((value = nvram_get(*argv)) && puts(value) < 0) return 1;
			}
		} else if (!strcmp(*argv, "set")) {
			if (!*++argv || !**argv) usage();
			{
				if (strlen(*argv) >= sizeof(buf)) usage();
				strcpy(value = buf, *argv);
				name = strsep(&value, "=");
				if (!value || !*name) usage();
				if (nvram_set(name, value)) return 1;
			}
		} else if (!strcmp(*argv, "unset")) {
			if (!*++argv || !**argv) usage();
			if (nvram_unset(*argv)) return 1;
		} else if (!strcmp(*argv, "commit") || !strcmp(*argv, "save")) {
			if (nvram_commit()) return 1;
		} else if (!strcmp(*argv, "show") ||
		           !strcmp(*argv, "dump")) {
			if (nvram_getall(buf, sizeof(buf))) return 1;
			for (name = buf; *name; name += strlen(name) + 1)
				if (puts(name) < 0) return 1;
			size = sizeof(struct nvram_header) + (int)(name - buf);
			if (**argv != 'd')
				fprintf(stderr, "size: %d bytes (%d left)\n",
				        size, NVRAM_SPACE - size);
		} else if (!strcmp(*argv, "loaddefault")) {
			/* Same live reset as the historical frontend. Only an
			 * explicit commit or save publishes it to the disk. */
			if (nvram_loaddefault()) return 1;
		} else if (!strcmp(*argv, "version")) {
			/* Consume each value before requesting the next. Preserve
			 * the historical final blank line without concatenation. */
			if (printf("Boot Loader Version : CFE %s\n", nvram_safe_get("pmon_ver")) < 0 ||
			    printf("OS Version : Linux %s\n\n", nvram_safe_get("os_version")) < 0) return 1;
		} else usage();
	}
	return fflush(stdout) || ferror(stdout) ? 1 : 0;
}
