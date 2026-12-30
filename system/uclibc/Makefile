# SPDX-License-Identifier: MIT
# Run in system/uclibc. All temporary files stay under work.
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
export LC_ALL := C
ifneq ($(words $(CURDIR)),1)
$(error Use a build path without spaces)
endif
ROOT := $(CURDIR)
HOSTCC := gcc
W := $(ROOT)/work
SDK := $(W)/compiler
CROSS := $(SDK)/bin/mipsel-linux-uclibc-
LIBC := $(W)/uClibc-0.9.29
LINK := $(W)/link
SUPPORT := ../toolchain
GCCSRC := $(abspath $(SUPPORT)/gcc-4.2.3/gcc)
LINUX := $(SUPPORT)/linux-2.6.22
GINC := $(SDK)/lib/gcc/mipsel-linux-uclibc/4.2.3/include
LIBS := ld-uClibc.so.0 libc.so.0 libcrypt.so.0 libdl.so.0 libm.so.0 libpthread.so.0
OUT := $(addprefix work/guest/lib/,$(LIBS))

# Keep the compiler local. Recreate the target headers from source.
.PHONY: tools all clean
tools: work/tools.ready
work/tools.ready: Makefile linux-headers $(SUPPORT)/linux-headers.sh \
                  $(shell find $(LINUX) $(GCCSRC) -type f) $(UCLIBC_ARCHIVE)
	test ! -L work && mkdir -p work
	cp -al ../../build/cross/host $(SDK)
	mkdir -p $(SDK)/mipsel-linux-uclibc
	ln -sfn ../include $(SDK)/mipsel-linux-uclibc/sys-include
	mkdir -p $(SDK)/include $(GINC)
	cp $(GCCSRC)/ginclude/float.h $(GCCSRC)/ginclude/std*.h $(GINC)/
	cp $(GCCSRC)/gsyslimits.h $(GINC)/syslimits.h
	cat $(GCCSRC)/limitx.h $(GCCSRC)/glimits.h $(GCCSRC)/limity.h > $(GINC)/limits.h
	tar -xOjf "$(UCLIBC_ARCHIVE)" uClibc-0.9.29/include/limits.h > $(SDK)/include/limits.h
	sh $(SUPPORT)/linux-headers.sh $(LINUX) linux-headers $(SDK)/include
	touch $@

PREPARE_RPC := sh rpc-gnu.sh
include runtime.mk
work/libc.configured: classify.c math.patch rpc-gnu.sh rpc-files rpc-gnu.patch rpc-wire.patch rpc-service.patch rpc-if.h programs.c
# Prepare the library headers before compiling GCC support objects.
$(BOOT)/tm.h: work/libc.configured
GCCFLAGS += -idirafter $(LIBC)/include
all: $(OUT)
work/guest/lib/%: work/libc.ready
	mkdir -p $(@D)
	$(CROSS)strip -o $@ $(LIBC)/lib/$*
	chmod 755 $@

clean:
	rm -rf -- work
