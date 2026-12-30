# SPDX-License-Identifier: MIT
# Run in the unpacked clients directory via the top-level services target.
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
export LC_ALL := C
HERE := $(dir $(abspath $(firstword $(MAKEFILE_LIST))))
ROOT := $(abspath $(HERE)/..)
RUN := $(ROOT)/system/uclibc/work
LINK := $(abspath ../support)
CROSS := $(CURDIR)/compiler/bin/mipsel-linux-uclibc-
CC := $(CROSS)gcc
LDARGS := -B$(LINK)/ -Wl,-rpath-link,$(RUN)/guest/lib
WOL := -march=mips32 -msoft-float -fPIC -fno-stack-protector -g0 -std=gnu89 -Os -fcommon -D_GNU_SOURCE
POL := util event io chunk atom object log diskcache main config local http client server \
       auth tunnel http_parse parse_time dns forbidden md5import ftsimport socks mingw
EV := event evthread buffer bufferevent bufferevent_sock bufferevent_filter bufferevent_pair \
      listener bufferevent_ratelim evmap log evutil evutil_rand strlcpy select poll epoll \
      signal event_tagging http evdns evrpc
Z := adler32 compress crc32 gzio uncompr deflate trees zutil inflate infback inftrees inffast
TOOLS := tor-disable tor-enable tor-monitor tor-preinit tor-respawn
LIBEVENT := libevent-2.0.21-stable
OLDZ := zlib-1.2.3
OBJS := $(addprefix polipo/,$(addsuffix .o,$(POL))) \
        $(addprefix $(LIBEVENT)/,$(addsuffix .o,$(EV))) \
        $(addprefix $(OLDZ)/,$(addsuffix .o,$(Z))) wol/wol.o
OUTPUTS := $(addprefix helpers/,$(TOOLS)) polipo/polipo wol/wol \
           $(LIBEVENT)/libevent-2.0.so.5.1.9 $(OLDZ)/installed
.PHONY: objects all
objects: $(OBJS) $(addprefix helpers/,$(addsuffix .o,$(TOOLS)))
all: $(OUTPUTS)

polipo/%.o: polipo/%.c $(HERE)client-debug.sh
	cd polipo && bash $(HERE)client-debug.sh $(@F)
$(LIBEVENT)/%.o: $(LIBEVENT)/%.c $(HERE)client-debug.sh
	cd $(LIBEVENT) && bash $(HERE)client-debug.sh $(@F)
$(OLDZ)/%.o: $(OLDZ)/%.c $(HERE)clients.mk
	cd $(OLDZ) && $(CC) -fPIC -Os -DUSE_MMAP -c -o $(@F) $(<F)
wol/wol.o: wol/wol.c $(HERE)clients.mk
	cd wol && $(CC) $(WOL) -c wol.c -o wol.o

# Keep the original file names. Two historical helper versions have prefixes.
helpers/tor-disable.o: helpers/tor-disable.c
helpers/tor-enable.o: helpers/V3tor-enable.c
helpers/tor-monitor.o: helpers/V2tor-monitor.c
helpers/tor-preinit.o: helpers/tor-preinit.c
helpers/tor-respawn.o: helpers/tor-respawn.c
$(addprefix helpers/,$(addsuffix .o,$(TOOLS))):
	cd helpers && $(CC) -c $(<F) -o $(@F)
$(addprefix helpers/,$(TOOLS)): %: %.o
	cd helpers && $(CC) $(LDARGS) -o $(@F) $(<F)
polipo/polipo: $(addprefix polipo/,$(addsuffix .o,$(POL)))
	cd polipo && $(CC) $(LDARGS) -Os -g -Wall -fno-strict-aliasing \
	    -o polipo $(addsuffix .o,$(POL))
$(LIBEVENT)/libevent-2.0.so.5.1.9: $(addprefix $(LIBEVENT)/,$(addsuffix .o,$(EV)))
	cd $(LIBEVENT) && $(CC) $(LDARGS) -shared \
	    -Wl,-soname,libevent-2.0.so.5 -o $(@F) $(addsuffix .o,$(EV))
$(OLDZ)/libz.so.1.2.3: $(addprefix $(OLDZ)/,$(addsuffix .o,$(Z)))
	cd $(OLDZ) && $(CC) $(LDARGS) -shared \
	    -Wl,-soname,libz.so.1 -o $(@F) $(addsuffix .o,$(Z))
$(OLDZ)/installed: $(OLDZ)/libz.so.1.2.3
	$(CROSS)strip -o $@ $<
wol/wol: wol/wol.o
	cd wol && $(CC) $(LDARGS) -o wol wol.o

# Require current startup inputs even when the sources have not changed.
$(OUTPUTS) $(OLDZ)/libz.so.1.2.3: $(HERE)clients.mk $(LINK)/libc.so $(LINK)/libgcc.a $(RUN)/guest/lib/libc.so.0
