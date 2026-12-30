# SPDX-License-Identifier: MIT
# Bootstrap only the GCC files needed to build uClibc.
GCCFLAGS := -I. -I$(GCCSRC) -I$(GCCSRC)/../include -DIN_GCC -D__GCC_FLOAT_NOT_NEEDED -Os
CRTFLAGS := -finhibit-size-directive -fno-inline-functions -fno-exceptions \
            -fno-zero-initialized-in-bss -fno-toplevel-reorder
EXCEPT := -fexceptions -fnon-call-exceptions
BOOT := work/bootstrap
HELPERS := _ashldi3 _clz _divdi3 _fixdfdi _fixunsdfdi _moddi3
BOOTOBJS := $(addprefix $(BOOT)/,$(addsuffix .o,$(HELPERS)))
GCCFILES := $(shell find $(SUPPORT)/gcc-4.2.3 -type f)
bootstrap: work/bootstrap.ready
$(BOOT)/tm.h: $(SUPPORT)/target.defs $(GCCFILES) work/tools.ready
	mkdir -p $(BOOT)
	: > $(BOOT)/tconfig.h
	: > $(BOOT)/auto-host.h
	cat $< > $@
	awk '/^#define CRT_CALL_STATIC_FUNCTION/ && prev=="#if (defined _ABIO32 && _MIPS_SIM == _ABIO32)" {print prev; copy=1} \
	     copy {if (/^#endif/) {print "#endif"; exit} print} {prev=$$0}' $(GCCSRC)/config/mips/mips.h >> $@
	grep -q CRT_CALL_STATIC_FUNCTION $@

$(BOOT)/_divdi3.o $(BOOT)/_moddi3.o: EXTRA = $(EXCEPT)
$(BOOTOBJS): $(BOOT)/tm.h
	cd $(BOOT) && $(CROSS)gcc $(GCCFLAGS) -fPIC -c -DIN_LIBGCC2 -DL$(basename $(@F)) $(EXTRA) \
	    -o $(@F) $(GCCSRC)/libgcc2.c

$(BOOT)/crtbeginS.o: PART = BEGIN
$(BOOT)/crtendS.o: PART = END
$(BOOT)/crtbeginS.o $(BOOT)/crtendS.o: $(BOOT)/tm.h
	cd $(BOOT) && $(CROSS)gcc $(GCCFLAGS) -fPIC -c -DCRT_$(PART) -DCRTSTUFFS_O \
	    $(CRTFLAGS) -o $(@F) $(GCCSRC)/crtstuff.c

work/bootstrap.ready: $(BOOTOBJS) $(BOOT)/crtbeginS.o $(BOOT)/crtendS.o
	cd $(BOOT) && $(CROSS)ar rcs libgcc.a $(addsuffix .o,$(HELPERS))
	touch $@

# uClibc 0.9.29 ships its Kconfig parser. Use the supplied C files directly.
UCFLAGS := -o extra/config/conf CROSS=$(CROSS) \
           KERNEL_HEADERS=$(SDK)/include LIBGCC=$(W)/bootstrap/libgcc.a \
           'HOSTCC=$(HOSTCC) -std=gnu89 -fcommon' SECHO=@echo V=1 DISP=ver
work/libc.configured: $(UCLIBC_ARCHIVE) uclibc.patch \
                      dns.c uclibc.config work/tools.ready
	rm -rf -- work/uClibc-0.9.29
	tar -xjf $< -C work
	$(PREPARE_RPC)
	cd $(LIBC) && patch -p1 < $(ROOT)/uclibc.patch
	cp dns.c $(LIBC)/libc/inet/
	cp uclibc.config $(LIBC)/.config
	test ! -e $(LIBC)/libm/fpmacros.c && test ! -e $(LIBC)/libm/fp_private.h
	cp classify.c $(LIBC)/libm/
	cd $(LIBC) && patch -p1 < $(ROOT)/math.patch
	cd $(LIBC)/extra/config && for file in lex.zconf.c zconf.hash.c zconf.tab.c; do \
	    cp "$$file"_shipped "$$file" || exit 1; done
	cd $(LIBC)/extra/config && $(HOSTCC) -std=gnu89 -fcommon -O2 -o conf conf.c zconf.tab.c
	cd $(LIBC) && ./extra/config/conf -o extra/Configs/Config.in < /dev/null
	cd $(LIBC) && $(MAKE) $(UCFLAGS) 'MAKE=make -o extra/config/conf' pregen
	touch $@

# pregen has already installed the MIPS headers. Do not let a recursive
# library link recreate the common sys/ links while forward.c is compiling.
runtime: work/libc.ready
work/libc.ready: work/libc.configured work/bootstrap.ready runtime.mk
	test -e $(LIBC)/include/sys/user.h && test $(LIBC)/include/sys/user.h -ef $(LIBC)/libc/sysdeps/linux/mips/sys/user.h
	cd $(LIBC) && $(MAKE) $(UCFLAGS) -o headers 'MAKE=make -o extra/config/conf -o headers' all
	mkdir -p $(LINK)
	cd $(LIBC)/lib && cp -L crt1.o crti.o crtn.o uclibc_nonshared.a $(LINK)/
	$(CROSS)strip -o $(LINK)/libc.so.0 $(LIBC)/lib/libc.so.0
	$(CROSS)strip -o $(LINK)/ld-uClibc.so.0 $(LIBC)/lib/ld-uClibc.so.0
	$(CROSS)strip -o $(LINK)/libcrypt.so.0 $(LIBC)/lib/libcrypt.so.0
	cd $(LINK) && ln -sfn libcrypt.so.0 libcrypt.so
	printf 'GROUP ( %s/libc.so.0 %s/uclibc_nonshared.a )\n' $(LINK) $(LINK) > $(LINK)/libc.so
	touch $@
