# SPDX-License-Identifier: MIT
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
ROOT := $(CURDIR)
W := $(ROOT)/work
LINK := $(W)/link
HOSTCC := gcc
GCCSRC := $(abspath ../toolchain/gcc-4.2.3/gcc)
GCCFILES := $(shell find ../toolchain/gcc-4.2.3 -type f)
GCCFLAGS := -I. -I$(GCCSRC) -I$(GCCSRC)/../include -DIN_GCC -D__GCC_FLOAT_NOT_NEEDED -Os
CRTFLAGS := -finhibit-size-directive -fno-inline-functions -fno-exceptions \
            -fno-zero-initialized-in-bss -fno-toplevel-reorder
EXCEPT := -fexceptions -fnon-call-exceptions
RUNTIME := $(abspath ../uclibc/work)
CROSS := $(RUNTIME)/compiler/bin/mipsel-linux-uclibc-
.PHONY: all startup objects clean

# Only the application startup objects need a separate link directory.
work/libc.ready: $(RUNTIME)/libc.ready
	mkdir -p work
	cp -a $(RUNTIME)/link work/
	touch $@

include mk/startup.mk
include mk/busybox.mk
clean:
	rm -rf -- work
