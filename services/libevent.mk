# SPDX-License-Identifier: MIT
# Use the GNU MIPS toolchain used by OpenSSL. Leave the panel library alone.
# TLS belongs to the application. Keep host pkg-config results out of the cross build.
# This Linux target needs no Windows manifest tool. Avoid probing the host mt.
libevent_files := build/libevent/lib/libevent.a build/libevent/lib/libevent_pthreads.a \
                  build/libevent/include/event2/event-config.h build/libevent/include/event2/event.h \
                  build/libevent/include/event2/thread.h

.PHONY: libevent
libevent: $(libevent_files)

$(libevent_files) &: services/src/libevent-2.1.13-stable.tar.gz services/libevent.mk
	rm -rf build/libevent/src
	mkdir -p build/libevent/src build/libevent/lib
	tar -C build/libevent/src --no-same-owner --strip-components=1 -xzf $<
	cd build/libevent/src && MANIFEST_TOOL=: PKG_CONFIG=/bin/false LDFLAGS=-static \
	    CFLAGS="-Os -march=mips32 -ffunction-sections -fdata-sections" \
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
