# SPDX-License-Identifier: MIT
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
export LC_ALL := C
# A dry run must not enter directories created by the build.
submake := $(if $(findstring n,$(firstword -$(MAKEFLAGS))),,+)$(MAKE)
build:
	mkdir -p $@

include services/libevent.mk
include router/router.mk
include kernel/kernel.mk
include system/system.mk
RUNTIME := $(CURDIR)/system/uclibc/work
include services/privoxy.mk
include services/openssl.mk
include services/zlib.mk
include services/curl.mk
include services/tor.mk
include services/services.mk
include rootfs/image.mk

# Check the host tools before starting the compiler build.
tools :=
goals := $(or $(MAKECMDGOALS),all)
ifneq ($(filter all install ramdisk,$(goals)),)
tools := cc gcc mipsel-linux-gnu-gcc mipsel-linux-gnu-ld bash perl awk m4 bison flex bc patch tar gzip xz bzip2
endif
ifneq ($(filter all install ramdisk services privoxy,$(goals)),)
tools += autoconf autoheader
endif
ifneq ($(filter openssl service-libs curl tor services,$(MAKECMDGOALS)),)
tools += perl tar xz mipsel-linux-gnu-gcc mipsel-linux-gnu-ar mipsel-linux-gnu-ranlib mipsel-linux-gnu-strip
endif
ifneq ($(filter zlib libevent service-libs curl tor services,$(MAKECMDGOALS)),)
tools += tar gzip mipsel-linux-gnu-gcc mipsel-linux-gnu-ar mipsel-linux-gnu-ranlib mipsel-linux-gnu-nm
endif
ifneq ($(filter all install ramdisk services curl,$(goals)),)
tools += file
endif
ifneq ($(filter services curl tor,$(MAKECMDGOALS)),)
tools += patch
endif
ifneq ($(strip $(tools)),)
missing := $(shell for t in $(tools); do command -v "$$t" >/dev/null || echo "$$t"; done)
ifneq ($(filter autoconf autoheader,$(missing)),)
$(error Missing build tools: $(missing). On Debian or Ubuntu run 'sudo apt install autoconf')
endif
ifneq ($(strip $(missing)),)
$(error Missing build tools: $(missing). See Build from source in README.md)
endif
endif

.PHONY: service-libs
service-libs: openssl zlib libevent

.PHONY: all clean help install
all: kernel ramdisk
	@echo 'Built build/vmlinux and build/router.cpio.'
	@if test ! -e local/state.ext4; then echo 'For a new router, run ./create-disk.sh once.'; fi
	@echo 'Start with ./run.sh and open the panel URL it prints in your Linux browser.'
	@echo 'For the serial console alone, use ./run.sh --console.'

# Install a standalone copy. Each instance owns its private settings disk.
PREFIX ?= $(HOME)/wndr-2026-run
run_dir := $(DESTDIR)$(PREFIX)
install: kernel ramdisk
	@test -n "$(run_dir)" && test "$(run_dir)" != /
	mkdir -p -m 700 "$(run_dir)"
	install -m 755 run.sh lan-lease.sh create-disk.sh "$(run_dir)/"
	install -m 644 build/vmlinux build/router.cpio README.md "$(run_dir)/"
	cp -R LICENSES docs "$(run_dir)/"
	@echo 'Installed in $(run_dir). Existing settings are untouched.'
	@if test ! -e "$(run_dir)/local/state.ext4"; then echo 'Copy a stopped router’s local/state.ext4 or run ./create-disk.sh once in that directory.'; fi
	@echo 'Run ./run.sh from the installed directory to start the router.'

help:
	@echo 'make           Build both the kernel and the ramdisk'
	@echo 'make kernel    Build Linux for Malta'
	@echo 'make ramdisk   Build and pack the guest filesystem'
	@echo 'make router    Build the panel backend, networking and local tools'
	@echo '               Or build just management, network or utilities'
	@echo 'make runtime   Build the guest C library and its compiler'
	@echo 'make system    Build the C runtime, BusyBox and routing tools'
	@echo 'make services  Build Tor, Privoxy, curl, OpenSSL and Wake-on-LAN'
	@echo 'make privoxy   Build the MIPS proxy separately (requires GNU Autoconf)'
	@echo 'make openssl   Build OpenSSL 3.5 and its MIPS libraries in build/openssl/'
	@echo 'make zlib      Build the static MIPS compression library in build/zlib/'
	@echo 'make libevent  Build libevent and its thread support in build/libevent/'
	@echo 'make service-libs  Build OpenSSL, zlib and libevent together'
	@echo 'make curl      Build the MIPS HTTP and HTTPS client in build/curl/'
	@echo 'make tor       Build Tor and its two utilities in build/tor/'
	@echo 'make install   Copy a standalone router to ~/wndr-2026-run or PREFIX=path'
	@echo 'make clean     Remove build outputs and work directories'

clean:
	rm -rf build system/busybox/work system/iproute2/work system/uclibc/work
