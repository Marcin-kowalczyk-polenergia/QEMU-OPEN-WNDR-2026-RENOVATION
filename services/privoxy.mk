# SPDX-License-Identifier: MIT
# Privoxy and Wake-on-LAN share the guest headers and startup objects.
proxy_sdk := build/service-sdk
proxy_cc := $(abspath $(proxy_sdk)/compiler/bin)/mipsel-linux-uclibc-
proxy_flags := -Os -g -std=gnu99 -fno-strict-aliasing -fdata-sections -ffunction-sections
proxy_ld := -Wl,--gc-sections -Wl,-rpath-link,$(RUNTIME)/guest/lib
proxy_env := PATH="$(abspath $(proxy_sdk)/compiler/bin):$$PATH" LD="$(proxy_cc)ld" \
             CC="$(proxy_cc)gcc -B$(abspath $(proxy_sdk))/support/" CFLAGS="$(proxy_flags)" \
             AR="$(proxy_cc)ar" RANLIB="$(proxy_cc)ranlib" NM="$(proxy_cc)nm" STRIP="$(proxy_cc)strip"
pcre := build/proxy/pcre2-10.50
privoxy := build/proxy/privoxy-4.2.0-stable

.PHONY: privoxy
privoxy: build/proxy/privoxy

# The same headers and startup objects as the other services, without unpacking them.
$(proxy_sdk)/.ready: build/.support services/portable.sh services/runtime.sh services/system-headers \
                     services/kernel.h services/sysctl.h services/prctl.h services/netdb.h services/privoxy.mk
	rm -rf $(proxy_sdk)
	bash services/portable.sh "$(abspath $(proxy_sdk))"
	bash services/runtime.sh "$(abspath $(proxy_sdk))/support"
	touch $@

# The POSIX adapter pulls in the 8-bit library. Skip the host utilities and tests.
$(pcre)/libpcre2-posix.la: services/src/pcre2-10.50.tar.bz2 $(proxy_sdk)/.ready
	rm -rf $(pcre)
	mkdir -p build/proxy
	tar -C build/proxy --no-same-owner -xjf $<
	cd $(pcre) && $(proxy_env) LDFLAGS="$(proxy_ld)" \
	    ./configure --quiet --host=mipsel-linux-uclibc --build="$$(sh ./config.guess)" \
	    --disable-shared --enable-static --disable-jit --disable-unicode \
	    --disable-pcre2-16 --disable-pcre2-32
	$(submake) -C $(pcre) libpcre2-posix.la

# Use IPv4 with the guest resolver. Keep pthread ahead of the libc alias in libgcc_s.
build/proxy/privoxy: services/src/privoxy_4.2.0.orig.tar.gz services/privoxy.patch $(pcre)/libpcre2-posix.la
	rm -rf $(privoxy)
	tar -C build/proxy --no-same-owner -xzf $<
	patch -d $(privoxy) -p1 -F0 --batch < services/privoxy.patch
	cd $(privoxy) && autoheader && autoconf
	cd $(privoxy) && $(proxy_env) CPPFLAGS="-D_GNU_SOURCE -I$(abspath $(pcre))/src" \
	    LDFLAGS="$(proxy_ld) -Wl,-z,noexecstack -L$(abspath $(pcre))/.libs" \
	    ./configure --quiet --host=mipsel-linux-uclibc --build="$$(sh ./config.guess)" \
	    --prefix=/usr --sysconfdir=/etc/privoxy \
	    --disable-ipv6-support --disable-toggle --disable-force --disable-fast-redirects \
	    --disable-stats --disable-image-blocking --disable-trust-files --disable-editor \
	    --disable-pcre-jit-compilation --disable-client-tags --disable-zlib \
	    --without-openssl --without-wolfssl --without-mbedtls --without-brotli --without-zstd
	$(submake) -C $(privoxy) PTHREAD_LIB=-lpthread privoxy
	$(proxy_cc)strip -o $@ $(privoxy)/privoxy
