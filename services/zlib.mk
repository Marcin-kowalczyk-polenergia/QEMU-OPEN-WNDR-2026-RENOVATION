# SPDX-License-Identifier: MIT
# Keep the headers and archive together for consumers using --with-zlib.
zlib_files := build/zlib/lib/libz.a build/zlib/include/zlib.h build/zlib/include/zconf.h

.PHONY: zlib
zlib: $(zlib_files)

$(zlib_files) &: services/src/zlib-1.4.tar.gz services/zlib.mk
	rm -rf build/zlib/src
	mkdir -p build/zlib/src build/zlib/include build/zlib/lib
	tar -C build/zlib/src --no-same-owner --strip-components=1 -xzf $<
	cd build/zlib/src && CHOST=mipsel-linux-gnu CC=mipsel-linux-gnu-gcc \
	    CFLAGS="-Os -march=mips32 -ffunction-sections -fdata-sections" LDFLAGS=-static \
	    ./configure --static
	$(submake) -C build/zlib/src libz.a
	install -m 644 build/zlib/src/zlib.h build/zlib/src/zconf.h build/zlib/include/
	install -m 644 build/zlib/src/libz.a build/zlib/lib/
