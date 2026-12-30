#!/bin/bash
# SPDX-License-Identifier: MIT
# Prepare the historical library and application sources in build/services.
set -euo pipefail
files=$1
here=$PWD/services
mkdir -p "$2"
cd "$2"
mkdir -p ww/curl-7.23.1/source new headers/openssl zlib
unpack() {
    tar -C "$2" -xzf "$files/$1.tar.gz" --no-same-owner --no-same-permissions \
        --exclude='*_ubsec*' --exclude=rpc_des.h --exclude='geoip' --exclude='geoip6' \
        --exclude='*.py' "${@:3}"
}
unpack openssl-0.9.7f ww
mv ww/openssl-0.9.7f ww/openssl
unpack curl-7.23.1 ww/curl-7.23.1/source --strip-components=1
for source in openssl-1.0.1c libevent-2.0.21-stable zlib-1.2.8 tor-0.2.4.21; do
    unpack "$source" new
done
# The generated headers retain the upstream template text and the selected configure results.
configure() {
    awk -v output="$2" -v template="${2##*/}.in" -f "$here/configure.awk" "$here/$1.defs" "$2.in" > "$2"
}
(
    cd ww/curl-7.23.1/source
    configure curl lib/curl_config.h
    configure curl src/curl_config.h
    configure curlbuild include/curl/curlbuild.h
    printf '%s\n' '/* built-in manual is disabled, blank function */' '#include "hugehelp.h"' 'void hugehelp(void) {}' > src/hugehelp.c
)
(
    cd new/libevent-2.0.21-stable
    configure event config.h
    sed -f make-event-config.sed config.h > include/event2/event-config.h
)
(cd new/tor-0.2.4.21; configure tor orconfig.h)
sed -i 's/^#ifdef HAVE_UNISTD_H.*/#if 1    \/* was set to #if 1 by .\/configure *\//;s/^#ifdef HAVE_STDARG_H.*/#if 1    \/* was set to #if 1 by .\/configure *\//' new/zlib-1.2.8/zconf.h
cp "$here/ww.build" ww/openssl/crypto/buildinf.h
cp "$here/feb.build" new/openssl-1.0.1c/crypto/buildinf.h
sed -i '/^#ifndef OPENSSL_NO_DYNAMIC_ENGINE$/i #ifndef OPENSSL_THREADS\n# define OPENSSL_THREADS\n#endif
/^#define OPENSSLDIR/s|"/usr/local/ssl"|"/usr/local/ssl/ssl"|
s|/usr/local/ssl|/home/kaktus9/Desktop/SRC/TOR/CC/NEW_TOR/out_deps/openssl|g' new/openssl-1.0.1c/crypto/opensslconf.h
for dir in ww/openssl new/openssl-1.0.1c; do cp "$here/rpc_des.h" "$dir/crypto/des/"; done
cp -L ww/openssl/include/openssl/*.h headers/openssl/
cp -a new/openssl-1.0.1c june
sed -i 's/Sun Feb 16 18:04:57 CET 2014/Wed Jun 26 18:03:47 CEST 2013/' june/crypto/buildinf.h
sed -i 's|/CC/NEW_TOR/out_deps/|/CC/deps/|g' june/crypto/opensslconf.h
cd new
while IFS=$'\t' read -r to from; do
    mkdir -p "${to%/*}"
    cp -L "$from" "$to"
done < "$here/headers.tsv"
