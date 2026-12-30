# SPDX-License-Identifier: MIT
# Application startup differs from the internal uClibc bootstrap.
APPFLAGS := $(GCCFLAGS) -Dinhibit_libc
ORIGINAL := /home/gracecsm/toolchains/src/toolchains/linux-2.6/buildroot/toolchain_build_mipsel/gcc-4.2.3/gcc

work/link/options.h: work/libc.ready $(GCCFILES) ../toolchain/application.h ../toolchain/tconfig.h ../toolchain/auto-host.h
	mkdir -p work/link
	cp ../toolchain/application.h work/link/tm.h
	cp ../toolchain/tconfig.h ../toolchain/auto-host.h work/link/
	cd $(GCCSRC) && awk -f opt-gather.awk ada/lang.opt fortran/lang.opt java/lang.opt \
	    treelang/lang.opt c.opt common.opt config/mips/mips.opt config/linux.opt > $(LINK)/options.list
	cd $(GCCSRC) && awk -f opt-functions.awk -f opth-gen.awk $(LINK)/options.list > $(LINK)/options.h

work/link/crtbegin.o: PART = BEGIN
work/link/crtend.o: PART = END
work/link/crtbegin.o work/link/crtend.o: work/link/options.h
	cd $(LINK) && $(CROSS)gcc $(APPFLAGS) -c -DCRT_$(PART) -DCRTSTUFFT_O $(CRTFLAGS) \
	   -o $(@F) $(GCCSRC)/crtstuff.c

# The archive members have DWARF line records. Preserve the corrected
# longlong.h notice, restoring just the original debug coordinates.
work/link/libgcc.a: work/link/options.h mk/startup.mk
	set -e; cd $(LINK); \
	for part in _clz _udivdi3 _umoddi3; do \
	    case $$part in \
	        _clz) symbol=__clz_tab; extra='' ;; \
	        *) symbol=_$$part; extra='$(EXCEPT)' ;; \
	    esac; \
	    set -- $(CROSS)gcc $(APPFLAGS) -fPIC -g -DIN_LIBGCC2 -DL$$part $$extra; \
	    "$$@" -E $(GCCSRC)/libgcc2.c > original.i; \
	    sed -E '/^# [0-9]+ "/s|$(GCCSRC)/|$(ORIGINAL)/|g; /^# 58 ".*\/longlong\.h"/s/^# 58 /# 45 /' \
	        original.i > libgcc2.i; \
	    "$$@" -S libgcc2.i -o - > libgcc2.s; \
	    printf '\n.hidden %s\n' "$$symbol" >> libgcc2.s; \
	    $(CROSS)gcc -c libgcc2.s -o "$$part.o"; \
	done
	cd $(LINK) && $(CROSS)ar rcs libgcc.a _clz.o _udivdi3.o _umoddi3.o

# Declarations for two weak frame registration symbols. Link time only.
work/link/libgcc_s.so: work/libc.ready ../toolchain/decl.ver ../toolchain/decl.S
	mkdir -p work/link
	cp ../toolchain/decl.S $(LINK)/
	cd $(LINK) && $(CROSS)gcc -nostdlib -shared \
	   -Wl,-soname,libgcc_s.so.1,--version-script,$(ROOT)/../toolchain/decl.ver \
	   decl.S -o libgcc_s.so

startup: work/startup.ready
work/startup.ready: work/link/crtbegin.o work/link/crtend.o work/link/libgcc.a work/link/libgcc_s.so
	touch $@
