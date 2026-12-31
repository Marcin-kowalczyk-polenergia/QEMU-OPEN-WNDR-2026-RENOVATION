# SPDX-License-Identifier: MIT
LINUX_VERSION := 6.1.197
LINUX := build/linux-$(LINUX_VERSION)
LINUX_SOURCE := kernel/linux-$(LINUX_VERSION)-malta.tar.xz
KFLAGS := ARCH=mips CROSS_COMPILE=mipsel-linux-gnu-
# The assembler embeds its working directory in the MIPS vDSO.
VDSO := 'CFLAGS_vgettimeofday.o=-include $$(c-gettimeofday-y) -fdebug-prefix-map=$$(CURDIR)=.' \
        'AFLAGS_elf.o=-Wa,--debug-prefix-map=$$(CURDIR)=.' \
        'AFLAGS_sigreturn.o=-Wa,--debug-prefix-map=$$(CURDIR)=.'

.PHONY: kernel
kernel: build/vmlinux
$(LINUX)/.prepared: kernel/e1000-tso-tx-bytes.patch $(LINUX_SOURCE) | build
	rm -rf $(LINUX)
	tar -C build --no-same-owner -xf $(LINUX_SOURCE)
	patch -d $(LINUX) -F0 -p1 --batch --forward < $<
	touch $@

build/vmlinux: kernel/wndr-malta-tx.config $(LINUX)/.prepared kernel/kernel.mk
	# Restore the Linux include path used by the Malta device tree.
	mkdir -p $(LINUX)/scripts/dtc/include-prefixes
	ln -sfn ../../../include/dt-bindings $(LINUX)/scripts/dtc/include-prefixes/dt-bindings
	cp $< $(LINUX)/.config
	$(submake) -C $(LINUX) $(KFLAGS) olddefconfig
	$(submake) -C $(LINUX) $(KFLAGS) $(VDSO) KBUILD_BUILD_USER=wndr KBUILD_BUILD_HOST=malta \
	    KBUILD_BUILD_VERSION=1 KBUILD_BUILD_TIMESTAMP='2026-12-30 12:53:40 +0000' vmlinux
	cp $(LINUX)/vmlinux $@.tmp
	mv $@.tmp $@
