# SPDX-License-Identifier: MIT
# Keep the router's HTTP/HTTPS scope and allow explicit proxy requests.
.PHONY: curl
curl: build/curl/curl

build/curl/curl: services/src/curl-8.24.0.tar.xz services/curl.mk services/curl-linux.patch \
                 $(openssl_dev) $(zlib_files)
	rm -rf build/curl/src
	mkdir -p build/curl/src
	tar -C build/curl/src --no-same-owner --strip-components=1 -xJf $<
	patch -d build/curl/src -p1 < services/curl-linux.patch
	cd build/curl/src && CC=mipsel-linux-gnu-gcc MANIFEST_TOOL=: FILECMD=file PKG_CONFIG=/bin/false \
	    CFLAGS="-Os -march=mips32 -ffunction-sections -fdata-sections" \
	    LDFLAGS="-static -Wl,--gc-sections,-z,noexecstack" LIBS="-latomic -lpthread" \
	    ./configure --quiet --build="$$(sh config.guess)" --host=mipsel-linux-gnu --prefix=/usr \
	    --enable-static --disable-shared --disable-dependency-tracking --disable-docs --disable-manual \
	    --with-openssl="$(abspath build/openssl)" --with-zlib="$(abspath build/zlib)" \
	    --with-ca-bundle=/etc/ssl/certs/ca-certificates.crt --without-ca-path \
	    --without-libpsl --without-brotli --without-zstd --without-libidn2 --without-nghttp2 \
	    --disable-cookies --disable-dict --disable-file --disable-ftp --disable-gopher \
	    --disable-imap --disable-ipfs --disable-ldap --disable-ldaps --disable-mqtt --disable-pop3 \
	    --disable-rtsp --disable-smtp --disable-telnet --disable-tftp --disable-websockets
	$(submake) -C build/curl/src/lib libcurl.la
	$(submake) -C build/curl/src/src CURL_LDFLAGS_BIN=-all-static curl
	mipsel-linux-gnu-strip -o $@ build/curl/src/src/curl
