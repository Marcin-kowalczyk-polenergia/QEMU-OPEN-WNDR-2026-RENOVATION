# SPDX-License-Identifier: MIT
service_files := build/openssl/openssl build/curl/curl $(tor_commands) \
                 build/proxy/privoxy build/services/wol

.PHONY: services
services: $(service_files)

# Keep the original Wake-on-LAN compiler flags and the uClibc toolchain used by Privoxy.
build/services/wol: services/wol/wol.c services/services.mk $(proxy_sdk)/.ready
	mkdir -p $(@D)
	$(proxy_cc)gcc -march=mips32 -msoft-float -fPIC -fno-stack-protector -g0 \
	    -std=gnu89 -Os -fcommon -D_GNU_SOURCE -idirafter $(RUNTIME)/uClibc-0.9.29/include \
	    -idirafter system/iproute2/work/sys -c $< -o $@.o
	$(proxy_cc)gcc -B$(abspath $(proxy_sdk))/support/ \
	    -Wl,-z,noexecstack -Wl,-rpath-link,$(RUNTIME)/guest/lib -o $@ $@.o
