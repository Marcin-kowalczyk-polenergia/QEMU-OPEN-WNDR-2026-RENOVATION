# SPDX-License-Identifier: MIT
# Tor and lan-admin use one MIPS build, including the target's generated headers.
# TLS belongs to the application. Keep host pkg-config results out of the cross build.
# This Linux target needs no Windows manifest tool. Avoid probing the host mt.
libevent_headers := $(addprefix build/libevent/include/event2/,event-config.h event.h thread.h \
                    buffer.h http.h keyvalq_struct.h util.h visibility.h)
libevent_files := build/libevent/lib/libevent.a build/libevent/lib/libevent_pthreads.a $(libevent_headers)
libevent_cflags := -Os -march=mips32 -mabi=32 -ffunction-sections -fdata-sections \
                   -fno-strict-aliasing -fstack-protector-strong -D_FORTIFY_SOURCE=2

.PHONY: libevent
libevent: $(libevent_files)

$(libevent_files) &: services/src/libevent-2.1.13-stable.tar.gz services/libevent.mk
	rm -rf build/libevent/src
	mkdir -p build/libevent/src build/libevent/lib
	tar -C build/libevent/src --no-same-owner --strip-components=1 -xzf $<
	cd build/libevent/src && CC="$(MIPS_CC)" MANIFEST_TOOL=: PKG_CONFIG=/bin/false LDFLAGS=-static \
	    CFLAGS="$(libevent_cflags)" \
	    ./configure --quiet --build="$$(sh build-aux/config.guess)" --host=mipsel-linux-gnu \
	    --enable-static --disable-shared --disable-openssl --disable-dependency-tracking \
	    --disable-samples --disable-libevent-regress
	# Generate the platform header before starting parallel compilation.
	$(submake) -C build/libevent/src include/event2/event-config.h
	$(submake) -C build/libevent/src libevent.la libevent_pthreads.la
	$(submake) -C build/libevent/src DESTDIR= includedir="$(abspath build/libevent/include)" \
	    install-includeHEADERS install-include_event2HEADERS install-nodist_include_event2HEADERS
	install -m 644 build/libevent/src/.libs/libevent.a build/libevent/src/.libs/libevent_pthreads.a \
	    build/libevent/lib/
