# SPDX-License-Identifier: MIT
HOSTCC ?= cc
HOSTFLAGS ?= -O2 -Wall -Wextra -std=c99
build/host/%: rootfs/%.c
	mkdir -p $(@D)
	$(HOSTCC) $(HOSTFLAGS) -o $@ $< $(if $(filter compress,$*),-lz)

build/ld.so.cache: build/host/cache
	$< > $@

# The last column names a local source for files, or a target for symbolic links.
overlay := $(shell awk '$$3 ~ /^10/ && $$9 ~ /^(rootfs|LICENSES)\// {print $$9}' rootfs/layout)
.PHONY: ramdisk
ramdisk: build/router.cpio
build/router.cpio: rootfs/image.mk rootfs/layout $(overlay) build/ld.so.cache build/host/newc \
                   build/host/compress $(PRODUCTS) build/.busybox build/.routing $(service_files)
	build/host/newc < rootfs/layout > build/router.newc
	build/host/compress < build/router.newc > $@.tmp
	mv $@.tmp $@
	rm -f build/router.newc
