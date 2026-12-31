# SPDX-License-Identifier: MIT
# The router management tools already use this GNU MIPS toolchain.
# Keep its objects separate from the historical uClibc applications.
openssl_src := build/openssl/src
openssl_libs := $(openssl_src)/libssl.a $(openssl_src)/libcrypto.a
openssl_dev := build/openssl/include build/openssl/lib/libssl.a build/openssl/lib/libcrypto.a

.PHONY: openssl
openssl: build/openssl/openssl $(openssl_dev)

build/openssl/src/.configured: services/src/openssl-3.5.10-build.tar.xz services/openssl.mk
	rm -rf build/openssl/src
	mkdir -p build/openssl/src
	tar -C build/openssl/src --no-same-owner --strip-components=1 -xJf $<
	cd build/openssl/src && perl ./Configure linux-mips32 --cross-compile-prefix=mipsel-linux-gnu- \
	    --prefix=/usr --openssldir=/etc/ssl --libdir=lib no-shared no-dso no-tests no-docs \
	    threads -march=mips32 -Os -ffunction-sections -fdata-sections
	touch $@

# Passing -static to Configure disables threads. Use it only to link the command.
# Link the archives directly. Skip CMake and pkg-config exports for both
# the build and install trees. Default to the release date for the version string.
$(openssl_src)/apps/openssl $(openssl_libs) &: $(openssl_src)/.configured
	$(submake) -C $(openssl_src) build_sw \
	    BIN_LDFLAGS="-static -Wl,--gc-sections,-z,noexecstack" \
	    -o OpenSSLConfigVersion.cmake -o openssl.pc \
	    -o exporters/OpenSSLConfigVersion.cmake -o exporters/openssl.pc \
	    SOURCE_DATE_EPOCH="$${SOURCE_DATE_EPOCH:-$$(stat -c %Y $(openssl_src)/VERSION.dat)}"

build/openssl/openssl: $(openssl_src)/apps/openssl $(openssl_libs)
	mipsel-linux-gnu-strip -o $@ $<

# Both clients expect a conventional include/ and lib/ under one prefix.
build/openssl/include: | $(openssl_src)/.configured
	ln -sfn src/include $@

build/openssl/lib/%.a: $(openssl_src)/%.a
	mkdir -p build/openssl/lib
	ln -sfn ../src/$*.a $@
