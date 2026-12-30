#!/bin/sh
# SPDX-License-Identifier: MIT
# Run from the iproute2 source directory after the separate uClibc build.
set -eu
top=$PWD
link=$top/work/link
source=$top/work/gcc-4.2.3/gcc
common=$top/../toolchain
runtime=$(cd ../uclibc/work && pwd)
cross=$runtime/compiler/bin/mipsel-linux-uclibc-
mkdir -p "$link"
cp -R "$common/gcc-4.2.3" work/
cp -R support/gcc-4.2.3/. work/gcc-4.2.3/
cd "$link"
cp "$common/application.h" tm.h
cp "$common/tconfig.h" "$common/auto-host.h" .
(cd "$source"
    awk -f opt-gather.awk ada/lang.opt fortran/lang.opt java/lang.opt treelang/lang.opt \
        c.opt common.opt config/mips/mips.opt config/linux.opt > "$link/options.list"
    awk -f opt-functions.awk -f opth-gen.awk "$link/options.list" > "$link/options.h")
MAKEFLAGS= make -s -f "$source/config/mips/t-mips" srcdir="$source" fp-bit.c dp-bit.c

# The executable and shared object select different startup variants.
cp "$runtime/link/crt1.o" "$runtime/link/crti.o" "$runtime/link/crtn.o" .
cc=${cross}gcc
for side in begin end; do
    case $side in begin) define=BEGIN ;; end) define=END ;; esac
    for suffix in '' S; do
        case $suffix in S) variant='-DCRTSTUFFS_O -fPIC' ;; *) variant=-DCRTSTUFFT_O ;; esac
        "$cc" -I. -I"$source" -I"$source/../include" -idirafter "$runtime/uClibc-0.9.29/include" \
            -DIN_GCC -D__GCC_FLOAT_NOT_NEEDED -Os -Dinhibit_libc -c "-DCRT_$define" $variant \
            -finhibit-size-directive -fno-inline-functions -fno-exceptions \
            -fno-zero-initialized-in-bss -fno-toplevel-reorder -o "crt$side$suffix.o" "$source/crtstuff.c"
    done
done

# 'gcc-parts' lists the actual translation unit and hidden symbols for each part.
# Keep the corrected longlong.h notice. Restore just the old file and line
# markers for DWARF. Neither historical directory needs to exist.
original=/home/gracecsm/toolchains/src/toolchains/linux-2.6/buildroot/toolchain_build_mipsel/gcc-4.2.3/gcc
build=${original%/gcc}-final/gcc
while read -r part unit symbols; do
    case $unit in
        libgcc2.c) unit=$source/libgcc2.c; extra= ;;
        fp-bit.c|dp-bit.c) extra=-DFINE_GRAINED_LIBRARIES ;;
        *) exit 1 ;;
    esac
    if [ "$part" = _udivdi3 ]; then extra='-fexceptions -fnon-call-exceptions'; fi
    set -- "$cc" -I. -I"$source" -I"$source/../include" -idirafter "$runtime/uClibc-0.9.29/include" \
           -DIN_GCC -D__GCC_FLOAT_NOT_NEEDED -Os -Dinhibit_libc -fPIC -g -DIN_LIBGCC2 "-DL$part" $extra
    "$@" -E "$unit" > input.i
    sed -E '/^# [0-9]+ "/s|'"$source"'/|'"$original"'/|g; /^# 58 ".*\/longlong\.h"/s/^# 58 /# 45 /; /^# [0-9]+ "/s|'"$link"'//|'"$build"'//|' \
        input.i > "$part.i"
    "$@" -S "$part.i" -o - > "$part.s"
    for symbol in $symbols; do printf '.hidden %s\n' "$symbol" >> "$part.s"; done
    "$cc" -c "$part.s" -o "$part.o"
done < "$top/gcc-parts"
"${cross}ar" rcs libgcc.a $(awk '{print $1".o"}' "$top/gcc-parts")

# Two weak symbol declarations. This link input is never installed.
cp "$common/decl.S" .
"$cc" -nostdlib -shared -Wl,-soname,libgcc_s.so.1,--version-script,"$common/decl.ver" \
    decl.S -o libgcc_s.so
