#!/bin/sh
# SPDX-License-Identifier: MIT
# Collect the headers needed by the selected BusyBox applets.
set -eu
dest=$PWD/work/headers
gcc=../toolchain/gcc-4.2.3/gcc
libc=../uclibc/work/uClibc-0.9.29/include
linux=../toolchain/linux-2.6.22
mkdir -p "$dest/gcc" "$dest/system"
cp "$gcc"/ginclude/std*.h "$dest/gcc/"
cp "$gcc/gsyslimits.h" "$dest/gcc/syslimits.h"
cat "$gcc/limitx.h" "$gcc/glimits.h" "$gcc/limity.h" > "$dest/gcc/limits.h"

sh ../toolchain/linux-headers.sh "$linux" mk/system-headers "$dest/system"
while read -r path; do
    case $path in
        asm/*|linux/*|asm-generic/*) continue ;;
        *) install -Dm644 "$libc/$path" "$dest/system/$path" ;;
    esac
done < mk/system-headers
