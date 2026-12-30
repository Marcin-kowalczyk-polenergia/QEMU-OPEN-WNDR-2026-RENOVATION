#!/bin/bash
# SPDX-License-Identifier: MIT
# Recreate one historical debug build from the prepared source tree.
set -euo pipefail
export LC_ALL=C
root=$1
obj=$2
sdk=$root/compiler
cc=$root/compiler/bin/mipsel-linux-uclibc-gcc
prefix=/projects/hnd/tools/linux/hndtools-mipsel-linux-uclibc-4.2.3/
case "$obj" in
    zlib/*.lo)
        cd "$root/new/zlib-1.2.8"
        name=${obj##*/}
        "$cc" -O3 -D_LARGEFILE64_SOURCE=1 -DHAVE_HIDDEN -fPIC -c "${name%.lo}.c" -o "$root/$obj"
        exit 0 ;;
    src/*.o)
        cd "$root/new/tor-0.2.4.21"
        src=${obj%.o}.c
        case $obj in src/ext/curve25519_donna/*) src=src/ext/curve25519_donna/curve25519-donna.c ;; esac
        interim=${obj%.o}.i
        prefix_tor=/root/Desktop/SRC/NEW_TOR/most_recent_tor
        flags=(-g -O2 -D_FORTIFY_SOURCE=2 -Wstack-protector -fwrapv --param ssp-buffer-size=1 -fPIE -Wall -fno-strict-aliasing)
        includes=(-DHAVE_CONFIG_H -I. -I./src/ext -Isrc/ext -I./src/common -Isrc/common -I./src/or -Isrc/or
                  "-DSHARE_DATADIR=\"$prefix_tor/share\"" "-DLOCALSTATEDIR=\"$prefix_tor/var\"" "-DBINDIR=\"$prefix_tor/bin\"" -I./src/common)
        for lib in libevent_new openssl zlib; do includes+=("-I$root/new/out_deps/$lib/include"); done
        "$cc" "${includes[@]}" "${flags[@]}" -E "$src" -o "$interim.raw"
        destination=$obj
        from=$root/new/
        to=/root/Desktop/SRC/NEW_TOR/ ;;
    *) exit 2 ;;
esac
# Recreate compiler line markers only.
markers=()
markers+=(-e '/\/bits\/stat[.]h"/ {s/^# 41 /# 43 /;s/^# 68 /# 70 /;s/^# 115 /# 175 /;}')
markers+=(-e '/\/rpc\/netdb[.]h"/ {s/^# 39 /# 42 /;s/^# 40 /# 43 /;}')
sed -E "${markers[@]}" -e '/^# [0-9]+ "/ {s|'"$sdk"'/bin/\.\./|'"$prefix"'|g;s|'"$from"'|'"$to"'|g;}' "$interim.raw" > "$interim"
"$cc" "${flags[@]}" -c "$interim" -o "$destination"
