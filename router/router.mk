# SPDX-License-Identifier: MIT
MIPS_CC ?= mipsel-linux-gnu-gcc
override OUT := build
include router/link.mk
STATIC = -std=gnu99 -Wall -Wextra -Werror -Os -fno-strict-aliasing -D_FILE_OFFSET_BITS=64 \
         $(O32) -ffunction-sections -fdata-sections \
         -DWNDR_MANAGED -DWNDR_NETWORK
BARE = $(O32) -fPIC -ffreestanding -fno-builtin -fno-stack-protector \
       -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -Os -nostdlib
NAMES = librehost-nvram-shared.so nvram platform $(STATIC_PROGRAMS)
PRODUCTS = $(addprefix build/,$(NAMES))

.PHONY: router management network utilities
router: management network utilities
management: $(addprefix build/,boa-local router-control lan-admin router-state router-wan-probe nvram)
network: $(addprefix build/,brctl udhcpd fw-source vconfig)
utilities: $(addprefix build/,ntpclient bzip2 pci-irqs platform)
$(PRODUCTS): router/router.mk | build

# Build the small static tools with the same uClibc used in the guest.
$(addprefix $(UCLIBC)/lib/,libc.a crt1.o crti.o crtn.o): | build/.runtime
	@test -f $@
SMALL = $(O32) -mfp32 -Os -std=gnu99 -D_FILE_OFFSET_BITS=64 -ffunction-sections -fdata-sections \
        -fno-stack-protector -U_FORTIFY_SOURCE -isystem $(UCLIBC)/include
$(OBJ)/ntpclient/%.o: CFLAGS_LOCAL := $(SMALL) -D_GNU_SOURCE -Werror=format -Werror=pointer-sign
$(OBJ)/vlan/%.o: CFLAGS_LOCAL := $(SMALL) -D_GNU_SOURCE
$(OBJ)/malta/%.o $(OBJ)/bzip2/%.o: CFLAGS_LOCAL := $(SMALL)
$(foreach app,$(UCLIBC_STATIC),$(addprefix $(OBJ)/,$(addsuffix .o,$($(app)_OBJS)))): build/.runtime

# Short-lived declarations for link-time symbol resolution. Keep them out of the guest.
define imports
set -eu; d=$$(mktemp -d "$$PWD/build/link.XXXXXXXX"); \
trap 'rm -f -- "$$d/imports.so" && rmdir -- "$$d"' EXIT; \
$(MIPS_CC) $(O32) -fPIC -nostdlib -shared -Wl,--hash-style=sysv,-soname,libc.so.0 \
  -o "$$d/imports.so" $(1);
endef

build/librehost-nvram-shared.so: router/nvram/nvram-overlay.c router/nvram/defaults.inc router/nvram/libc-imports.s $(wildcard router/nvram/*.h)
	@$(call imports,router/nvram/libc-imports.s) \
	$(MIPS_CC) $(BARE) -fvisibility=hidden -shared \
	  -Wl,--hash-style=sysv,-soname,librehost-nvram-shared.so,--no-as-needed,-z,defs \
	  -o $@ $< "$$d/imports.so"

build/nvram: router/nvram/cli/entry.S router/nvram/cli/main.c router/nvram/libc-imports.s \
             $(wildcard router/nvram/cli/*.h) build/librehost-nvram-shared.so
	@$(call imports,router/nvram/libc-imports.s) \
	$(MIPS_CC) -U_FORTIFY_SOURCE -std=gnu99 -Wall -Wextra -Werror \
	  -Os -fPIC -fno-stack-protector -fno-builtin $(O32) \
	  -nostdlib -no-pie -s -I router/nvram/cli \
	  -Wl,--hash-style=sysv,-e,__start,--dynamic-linker=/lib/ld-uClibc.so.0 \
	  -Wl,-rpath-link,build router/nvram/cli/entry.S router/nvram/cli/main.c \
	  -Lbuild -l:librehost-nvram-shared.so "$$d/imports.so" -o $@

# The guest platform adapter calls the original uClibc open symbol.
build/platform: router/platform/start.S router/platform/platform.c router/platform/imports.s
	@$(call imports,router/platform/imports.s) \
	$(MIPS_CC) $(BARE) -U_TIME_BITS -U_FILE_OFFSET_BITS -no-pie -Wall -Wextra -Werror \
	  -Wl,-e,_start,--hash-style=sysv,--no-as-needed,-z,defs \
	  -Wl,--dynamic-linker=/lib/ld-uClibc.so.0 -o $@ \
	  router/platform/start.S router/platform/platform.c "$$d/imports.so"

# Keep the application objects separate from the C runtime and startup files.
$(OBJ)/event/%.o: CFLAGS_LOCAL := $(filter-out -DWNDR_MANAGED -DWNDR_NETWORK,$(STATIC))
$(OBJ)/wan/%.o: CFLAGS_LOCAL := $(STATIC) -Irouter/event
$(OBJ)/state/%.o: CFLAGS_LOCAL := $(STATIC) -Irouter/state -DWNDR_FIREWALL_AUDIT
$(OBJ)/bridge-utils/%.o: CFLAGS_LOCAL := $(O32) -std=gnu89 -Os -fPIC -DLINUX26 -DBCMQOS \
        -ffunction-sections -fdata-sections -Irouter/bridge-utils/libbridge
$(OBJ)/udhcp/%.o: CFLAGS_LOCAL := -std=gnu89 -fcommon -fno-strict-aliasing -O2 -fomit-frame-pointer \
        -Irouter/event -D_DEFAULT_SOURCE -DLINUX26 -DCOMBINED_BINARY -DNEW_WANDETECT -DVERSION='"0.9.8"' \
        -D_FORTIFY_SOURCE=2 -Werror=format-overflow -Werror=unused-result
$(OBJ)/libiptc/fw-rules.o: CFLAGS_LOCAL := -O2 -fno-strict-aliasing -std=gnu11 -Irouter/state
$(OBJ)/libiptc/libiptc/libip4tc.o: CFLAGS_LOCAL := -O2 -fno-strict-aliasing -std=gnu89 \
        -Irouter/libiptc/include -include router/libiptc/compat.h

$(OBJ)/%.o: router/%.c router/router.mk router/link.mk
	@mkdir -p $(@D)
	$(MIPS_CC) $(CFLAGS_LOCAL) -MMD -MP -c $< -o $@

-include $(foreach name,$(STATIC_PROGRAMS),$(addprefix $(OBJ)/,$(addsuffix .d,$($(name)_OBJS))))

# Boa 0.94.13 uses local header names, including the generated grammar header.
$(OBJ)/boa/%.o: router/boa/%.c $(wildcard router/boa/*.h) router/router.mk router/link.mk
	@mkdir -p $(@D)
	cd router/boa && LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=1797724800 $(MIPS_CC) -static $(boa-local_LINK) -c $*.c -o ../../$@

# Reuse a MIPS development tree if supplied.
ifeq ($(DEPS),build/libraries/deps)
DEPS_STAMP := build/libraries/.ready
$(DEPS_STAMP): $(shell find router/libraries -type f) router/management/headers
	rm -rf build/libraries
	$(submake) -C router/libraries CC="$(MIPS_CC)"
	touch $@
$(router-control_LIBS): | $(DEPS_STAMP)
	@test -f $@ || { echo "Missing $@. Run make clean and rebuild." >&2; exit 1; }
$(OBJ)/management/lan-admin.o: $(libevent_headers)
EVENT_INCLUDES := -isystem build/libevent/include
endif
CALLBACKS := rootfs/overlay/rehost/lan-dhcp-service rootfs/overlay/rehost/wan-dhcp-event
build/network-data.h: $(CALLBACKS) router/management/callbacks.sh | build
	sh router/management/callbacks.sh > $@.tmp && mv $@.tmp $@
build/random-compat.h: router/management/probe.sh router/router.mk | build
	sh router/management/probe.sh $(MIPS_CC) > $@.tmp && mv $@.tmp $@

MGMT = -Irouter/management -Ibuild -Irouter/event -Irouter/state -Irouter/state/components/broadcom \
       -isystem $(DEPS)/usr/include -isystem $(DEPS)/usr/include/mipsel-linux-gnu -pthread
$(OBJ)/management/router-control.o: build/network-data.h $(DEPS_STAMP)
$(OBJ)/management/router-control.o: CFLAGS_LOCAL := $(STATIC) $(MGMT) -DWNDR_SOURCE_DHCP \
        -DISP_DNS='"172.20.8.3"' -DISP_GATEWAY='"172.20.8.1"' -DISP_MASK='"255.255.254.0"'
$(OBJ)/management/event-random.o $(OBJ)/management/lan-admin.o: $(DEPS_STAMP)
$(OBJ)/management/event-random.o: build/random-compat.h
$(OBJ)/management/lan-admin.o $(OBJ)/management/event-random.o: CFLAGS_LOCAL := \
        $(filter-out -DWNDR_MANAGED -DWNDR_NETWORK,$(STATIC)) $(MGMT)
$(OBJ)/management/lan-admin.o: CFLAGS_LOCAL += $(EVENT_INCLUDES)
$(OBJ)/management/event-random.o: CFLAGS_LOCAL += -include build/random-compat.h

