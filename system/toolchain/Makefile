# SPDX-License-Identifier: MIT
# Run in build/cross. Only build the host programs. The guest startup files
# and libgcc routines are built alongside uClibc and the applications.
src := $(dir $(abspath $(firstword $(MAKEFILE_LIST))))
target := mipsel-linux-uclibc
prefix := $(CURDIR)/host
libexec := $(prefix)/libexec/gcc/$(target)/4.2.3
export PATH := $(prefix)/bin:$(PATH)
export CFLAGS := -O1 -std=gnu89 -fcommon -fno-strict-aliasing
common := --prefix=$(prefix) --target=$(target) --disable-nls --disable-multilib
binutils := gas/as-new ld/ld-new binutils/ar binutils/nm-new binutils/ranlib \
            binutils/strip-new binutils/objcopy binutils/objdump binutils/readelf
.PHONY: all
all: compiler.ready

binutils.ready:
	tar -xjf $(src)binutils-2.17.tar.bz2
	patch -d binutils-2.17 -F0 -p1 --batch < $(src)mips-pages.patch
	mkdir -p bin $(prefix)/bin
	cd bin && ../binutils-2.17/configure $(common) --disable-werror
	$(MAKE) -C bin MAKEINFO=true all-binutils all-gas all-ld
	set -e; for file in $(binutils); do \
	    name=$${file##*/}; install -m755 bin/$$file $(prefix)/bin/$(target)-$${name%-new}; \
	done
	touch $@

compiler.ready: binutils.ready
	tar -xjf $(src)gcc-core-4.2.3.tar.bz2
	mkdir -p cc $(libexec)
	cd cc && ../gcc-4.2.3/configure $(common) --enable-languages=c --enable-shared \
	    --enable-threads --with-abi=32 --with-tune=mips32 --with-gnu-as --with-gnu-ld \
	    --disable-libssp --disable-libmudflap --disable-libgomp
	$(MAKE) -C cc MAKEINFO=true TARGET-gcc="xgcc cpp cc1" all-gcc
	install -m755 cc/gcc/xgcc $(prefix)/bin/$(target)-gcc
	install -m755 cc/gcc/cpp $(prefix)/bin/$(target)-cpp
	install -m755 cc/gcc/cc1 $(libexec)/
	ln -s $(prefix)/bin/$(target)-as $(libexec)/as
	ln -s $(prefix)/bin/$(target)-ld $(libexec)/collect2
	touch $@
