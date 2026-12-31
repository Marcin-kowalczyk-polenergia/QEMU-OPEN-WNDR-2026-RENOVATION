# SPDX-License-Identifier: MIT
# Run in system/iproute2 with the sibling uClibc work tree already built.
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
export LC_ALL := C
W := $(CURDIR)/work
RUNTIME ?= $(abspath ../uclibc/work/guest/lib)
CROSS := $(abspath ../uclibc/work/compiler/bin)/mipsel-linux-uclibc-
CC := $(CROSS)gcc
GCCINC := $(shell $(CC) -print-file-name=include)
ABI := -mhard-float -mfp32
CFLAGS := -march=mips32 $(ABI) -fPIC \
          -nostdinc -isystem $(W)/sys -isystem $(GCCINC) -fno-stack-protector \
          -g0 -std=gnu89 -Os -fcommon -D_GNU_SOURCE -DRESOLVE_HOSTNAMES -Iinclude
TCFLAGS := $(CFLAGS) -DCONFIG_GACT -DCONFIG_GACT_PROB -Itc
IP_SRC := $(shell cat ip-units)
TC_SRC := $(shell cat tc-units)
IP_OBJ := $(addprefix work/ip-obj/,$(notdir $(IP_SRC:.c=.o)))
TC_OBJ := $(addprefix work/tc-obj/,$(notdir $(TC_SRC:.c=.o)))
APP := --dynamic-linker=/lib/ld-uClibc.so.0 link/crt1.o link/crti.o link/crtbegin.o
SO := -shared link/crti.o link/crtbeginS.o
END := link/libgcc.a link/libgcc_s.so $(RUNTIME)/libc.so.0 --end-group
LD := $(CROSS)ld -m elf32ltsmip -z noexecstack -rpath-link $(RUNTIME)
FILES := ip tc q_netem.so
OUT := $(addprefix work/out/,$(FILES))

.PHONY: all clean
all: $(OUT)
work/headers: Makefile prepare.sh system-headers $(shell find support -type f) \
              ../uclibc/work/libc.ready ../toolchain/linux-headers.sh
	sh prepare.sh
	touch $@

work/ready: work/headers ip-units tc-units $(shell find source -type f) \
            ../../router/libiptc/include/libiptc/ipt_kernel_headers.h
	cp -R source/. work/
	cp ../../router/libiptc/include/libiptc/ipt_kernel_headers.h work/include/libiptc/
	printf '%s\n' 'static char SNAPSHOT[] = "051007";' > work/include/SNAPSHOT.h
	cd work/tc && bison -d -t -o emp_ematch.yacc.c emp_ematch.y
	cd work/tc && flex -oemp_ematch.lex.c emp_ematch.l
	touch $@

work/support: work/headers runtime.sh gcc-parts
	test ! -e work/link || { echo 'Run make clean before changing runtime inputs.' >&2; exit 1; }
	sh runtime.sh
	touch $@

# Separate object lists retain both command lines and both link orders.
define iprule
work/ip-obj/$(notdir $(1:.c=.o)): work/ready
	cd work && $$(CC) $$(CFLAGS) -c $(1) -o $$(@:work/%=%)
endef
define tcrule
work/tc-obj/$(notdir $(1:.c=.o)): work/ready
	cd work && $$(CC) $$(TCFLAGS) $(2) -c $(1) -o $$(abspath $$@)
endef
$(foreach u,$(IP_SRC),$(eval $(call iprule,$(u))))
$(foreach u,$(TC_SRC),$(eval $(call tcrule,$(u))))
$(eval $(call tcrule,tc/q_netem.c,-fPIC))

work/out/ip: $(IP_OBJ) work/support
	cd work && $(LD) -o out/ip $(APP) $(IP_OBJ:work/%=%) --start-group $(END) \
	    link/crtend.o link/crtn.o
work/out/tc: $(TC_OBJ) work/support
	cd work && $(LD) -o out/tc $(APP) $(TC_OBJ:work/%=%) --start-group --export-dynamic \
	    $(RUNTIME)/libm.so.0 $(RUNTIME)/libdl.so.0 $(END) link/crtend.o link/crtn.o
work/out/q_netem.so: work/tc-obj/q_netem.o work/support
	cd work && $(LD) -o out/q_netem.so $(SO) tc-obj/q_netem.o --start-group $(END) \
	    link/crtendS.o link/crtn.o

clean:
	rm -rf -- work
