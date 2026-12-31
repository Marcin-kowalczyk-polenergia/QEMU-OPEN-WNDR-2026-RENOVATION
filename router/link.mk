# SPDX-License-Identifier: MIT
# Link the guest applications against the selected C libraries. Run at the repository root.
MIPS_CC ?= mipsel-linux-gnu-gcc
OBJ ?= build/objects
OUT ?= build/relinked
GNU_STATIC := router-control lan-admin router-state router-wan-probe brctl udhcpd fw-source boa-local
UCLIBC ?= system/uclibc/work/uClibc-0.9.29
UCLIBC_STATIC := ntpclient pci-irqs vconfig bzip2
STATIC_PROGRAMS := $(GNU_STATIC) $(UCLIBC_STATIC)
O32 := -march=mips32 -mabi=32
BR := brctl/brctl brctl/brctl_cmd brctl/brctl_disp libbridge/libbridge_devif \
      libbridge/libbridge_if libbridge/libbridge_init libbridge/libbridge_misc
DH := dhcpd arpping files leases serverpacket reserveip dhcpc clientpacket \
      script options socket packet pidfile frontend

ntpclient_OBJS := ntpclient/ntpclient
pci-irqs_OBJS := malta/pci-irqs
vconfig_OBJS := vlan/vconfig
bzip2_OBJS := $(addprefix bzip2/,bzip2 blocksort huffman crctable randtable compress decompress bzlib)
router-control_OBJS := management/router-control event/journal
lan-admin_OBJS := management/event-random management/lan-admin
router-state_OBJS := state/state
router-wan-probe_OBJS := wan/wan-probe event/journal
brctl_OBJS := $(addprefix bridge-utils/,$(BR))
udhcpd_OBJS := $(addprefix udhcp/,$(DH)) event/journal
fw-source_OBJS := libiptc/fw-rules libiptc/libiptc/libip4tc
boa-local_OBJS := $(addprefix boa/,y.tab lex.yy alias boa buffer cgi cgi_header config escape get hash ip log mmap_cache pipe queue read request response select signals util sublog timestamp)

router-state_LINK := $(O32) -Os -s -Wl,--gc-sections
router-wan-probe_LINK := $(router-state_LINK)
router-control_LINK := $(router-state_LINK)
lan-admin_LINK := $(router-state_LINK)
DEPS ?= build/libraries/deps
LIBDIR = $(DEPS)/usr/lib/mipsel-linux-gnu
router-control_LIBS = $(LIBDIR)/libjson-c.a $(LIBDIR)/libnettle.a
ifeq ($(DEPS),build/libraries/deps)
LIBEVENT ?= build/libevent/lib/libevent.a
else
LIBEVENT ?= $(LIBDIR)/libevent.a
endif
lan-admin_LIBS = $(LIBEVENT) $(router-control_LIBS)
router-control_LDLIBS := -pthread -lm -lrt -ldl -latomic
lan-admin_LDLIBS := $(router-control_LDLIBS)
brctl_LINK := $(O32) -Os -fPIC -s
udhcpd_LINK := -O2 -fno-strict-aliasing -fomit-frame-pointer
fw-source_LINK := -O2 -fno-strict-aliasing
boa-local_LINK := $(O32) -no-pie -fno-pie -fcommon -std=gnu89 -Os -s -D_GNU_SOURCE -fstack-protector-strong -ffunction-sections -fdata-sections -Wl,--gc-sections -I.

.PHONY: relink
relink: $(addprefix $(OUT)/,$(STATIC_PROGRAMS))

# Use the guest C library and its startup files for the four small utilities.
$(addprefix $(OUT)/,$(UCLIBC_STATIC)): EXTRA_LINK := -B$(UCLIBC)/lib/ $(O32) -mfp32 -s -Wl,--gc-sections
$(addprefix $(OUT)/,$(UCLIBC_STATIC)): $(addprefix $(UCLIBC)/lib/,libc.a crt1.o crti.o crtn.o)

define link_product
$(OUT)/$(1): $(addprefix $(OBJ)/,$(addsuffix .o,$($(1)_OBJS))) $$($(1)_LIBS) router/link.mk
	@mkdir -p $$(@D)
	$$(MIPS_CC) -static $$(EXTRA_LINK) $$($(1)_LINK) $$(filter $(OBJ)/%.o,$$^) $$($(1)_LIBS) $$($(1)_LDLIBS) -o $$@
endef
$(foreach name,$(STATIC_PROGRAMS),$(eval $(call link_product,$(name))))
