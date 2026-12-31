# SPDX-License-Identifier: MIT
include mk/profile.mk

override BB := work/src
INC := -nostdinc -isystem $(W)/headers/gcc -isystem $(W)/headers/system
NEED := work/headers.ready
APPLET := applets/built-in.o
ARCHIVES := $(addsuffix /lib.a,$(GROUPS))
PLACEHOLDERS := $(addsuffix /built-in.o,$(GROUPS))
BBINPUTS := $(shell find src)
BBLIBS := $(addprefix $(BB)/,$(ARCHIVES) $(PLACEHOLDERS))
BBENTRY := $(BB)/$(APPLET)
PROGRAM := $(BB)/busybox

# Keep the sources editable. A source change causes a fresh BusyBox build.
$(BB).ready: $(BBINPUTS) mk/profile.mk mk/busybox.mk work/libc.ready $(NEED)
	test ! -L work && rm -rf -- $(BB)
	cp -R src $(BB)
	cd $(BB) && mkdir -p $(GROUPS)
	touch $@

$(BB)/include/autoconf.h: $(BB).ready mk/choices.awk
	awk -f mk/choices.awk $(BB)/.config > $@

$(BB)/include/usage_compressed.h: $(BB)/include/autoconf.h mk/usage.awk
	cd $(BB) && $(HOSTCC) -Iinclude applets/usage.c -o usage
	cd $(BB) && ./usage > usage.raw
	cd $(BB) && bzip2 -1c usage.raw > usage.bz2
	cd $(BB) && od -An -v -tx1 -w16 usage.bz2 > usage.hex
	awk -v bytes=$$(wc -c < $(BB)/usage.raw) -f mk/usage.awk $(BB)/usage.hex > $@

# Compile each selected translation unit.
BASENAME = $(subst -,_,$(basename $(@F)))
$(BB)/%.o: $(BB)/include/usage_compressed.h
	cd $(BB) && $(CROSS)gcc $(INC) $(BBFLAGS) \
	   '-DKBUILD_BASENAME=KBUILD_STR($(BASENAME))' '-DKBUILD_MODNAME=KBUILD_STR($(BASENAME))' \
	   -c -o $*.o $*.c

$(BBENTRY): $(BB)/applets/applets.o
	cd $(BB) && $(CROSS)gcc -nostdlib -r -o $(APPLET) applets/applets.o

# These empty built-in.o files are archives in the original build.
$(addprefix $(BB)/,$(PLACEHOLDERS)): $(BB).ready
	cd $(BB) && $(CROSS)ar rcs $(patsubst $(BB)/%,%,$@)

.SECONDEXPANSION:
$(addprefix $(BB)/,$(ARCHIVES)): $(BB)/%/lib.a: $(BB).ready $$(addprefix $(BB)/$$*/,$$($$*_members))
	cd $(BB) && $(CROSS)ar rcs $*/lib.a $(addprefix $*/,$($*_members))

objects: $(BBENTRY) $(BBLIBS)
$(BB)/busybox_unstripped: $(BBENTRY) $(BBLIBS) work/startup.ready work/libc.ready
	cd $(BB) && $(CROSS)gcc -B$(LINK)/ -Wl,-rpath-link,$(LINK) \
	   -o busybox_unstripped -Wl,-z,noexecstack \
	   -Wl,--warn-common -Wl,--sort-common -Wl,--gc-sections \
	   -Wl,--start-group $(APPLET) $(ARCHIVES) $(PLACEHOLDERS) -Wl,--end-group \
	   -Wl,--start-group -lcrypt -Wl,--end-group

$(PROGRAM): $(BB)/busybox_unstripped
	cd $(BB) && $(CROSS)strip -s --remove-section=.note --remove-section=.comment \
	    busybox_unstripped -o busybox
all: $(PROGRAM)

work/headers.ready: work/libc.ready mk/system-headers mk/headers.sh ../toolchain/linux-headers.sh $(shell find ../toolchain/linux-2.6.22 -type f)
	rm -rf -- work/headers
	sh mk/headers.sh
	touch $@

