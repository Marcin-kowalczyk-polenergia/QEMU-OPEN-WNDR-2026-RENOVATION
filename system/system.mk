# SPDX-License-Identifier: MIT
# Use one native cross compiler for the runtime, shell, tools and services.
export UCLIBC_ARCHIVE := $(CURDIR)/system/uclibc/uClibc-0.9.29.tar.bz2
system_sources = $(shell find $(1) -name work -prune -o -type f -print)
.PHONY: system runtime busybox routing
system: busybox routing
runtime: build/.runtime
busybox: build/.busybox
routing: build/.routing

build/.compiler: system/toolchain/Makefile system/toolchain/mips-pages.patch $(wildcard system/toolchain/*.tar.bz2)
	rm -rf build/cross
	mkdir -p build/cross
	$(submake) -C build/cross -f "$(CURDIR)/system/toolchain/Makefile"
	touch $@

build/.runtime: build/.compiler system/system.mk \
                $(call system_sources,system/uclibc system/toolchain)
	$(submake) -C system/uclibc clean
	$(submake) -C system/uclibc all
	touch $@

build/.busybox: build/.runtime $(call system_sources,system/busybox)
	$(submake) -C system/busybox clean
	$(submake) -C system/busybox all
	touch $@

# The historical services also use these headers and MIPS startup objects.
build/.support: build/.runtime $(call system_sources,system/iproute2/support) \
                $(addprefix system/iproute2/,Makefile prepare.sh system-headers runtime.sh gcc-parts)
	$(submake) -C system/iproute2 clean
	$(submake) -C system/iproute2 work/support
	touch $@

build/.routing: build/.support $(call system_sources,system/iproute2/source) \
                system/iproute2/ip-units system/iproute2/tc-units router/libiptc/include/libiptc/ipt_kernel_headers.h
	$(submake) -C system/iproute2 all
	touch $@
