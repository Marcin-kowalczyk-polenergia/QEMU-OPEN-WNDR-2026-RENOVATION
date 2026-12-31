# SPDX-License-Identifier: MIT
# Stage the same three commands as the historical service without installing them.
tor_commands := build/tor/tor build/tor/tor-resolve build/tor/tor-gencert

.PHONY: tor
tor: $(tor_commands)

$(tor_commands) &: services/src/tor-0.4.9.18.tar.gz services/tor.mk services/tor-mips.patch \
                   $(openssl_dev) $(libevent_files) $(zlib_files)
	rm -rf build/tor/src
	mkdir -p build/tor/src
	tar -C build/tor/src --no-same-owner --strip-components=1 -xzf $<
	patch -d build/tor/src -p1 < services/tor-mips.patch
	# Python is only used for upstream tests. The MIPS build needs 64-bit atomics.
	cd build/tor/src && CC=mipsel-linux-gnu-gcc PKG_CONFIG=/bin/false tor_cv_PYTHON='' \
	    CFLAGS="-Os -march=mips32 -ffunction-sections -fdata-sections" \
	    LDFLAGS="-static -Wl,--gc-sections,-z,noexecstack" LIBS="-latomic -pthread" \
	    ./configure --quiet --build="$$(sh config.guess)" --host=mipsel-linux-gnu \
	    --prefix=/usr --sysconfdir=/etc --localstatedir=/var --enable-static-tor \
	    --with-openssl-dir="$(abspath build/openssl)" --with-libevent-dir="$(abspath build/libevent)" \
	    --with-zlib-dir="$(abspath build/zlib)" --disable-unittests --disable-dependency-tracking \
	    --disable-asciidoc --disable-manpage --disable-html-manual --disable-systemd --disable-lzma --disable-zstd
	$(submake) -C build/tor/src ARFLAGS=cr src/app/tor src/tools/tor-resolve src/tools/tor-gencert
	mipsel-linux-gnu-strip -o build/tor/tor build/tor/src/src/app/tor
	mipsel-linux-gnu-strip -o build/tor/tor-resolve build/tor/src/src/tools/tor-resolve
	mipsel-linux-gnu-strip -o build/tor/tor-gencert build/tor/src/src/tools/tor-gencert
