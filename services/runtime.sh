#!/bin/bash
# SPDX-License-Identifier: MIT
set -euo pipefail
export LC_ALL=C
[[ $# == 1 && $1 =~ ^/[a-zA-Z0-9_./+-]+$ && $PWD =~ ^/[a-zA-Z0-9_./+-]+$ ]] || exit 2
runtime=$PWD/system/uclibc/work
b=$PWD/system/iproute2/work
source=$b/gcc-4.2.3/gcc
cc=$runtime/compiler/bin/mipsel-linux-uclibc-gcc
link=$1
mkdir "$link"
cd "$link"
cp "$b"/link/{crt*.o,libgcc_s.so,_udivdi3.o,_clz.o,options.h,tm.h,auto-host.h,tconfig.h} .
cp "$runtime/uClibc-0.9.29/lib/Scrt1.o" .
original=/home/gracecsm/toolchains/src/toolchains/linux-2.6/buildroot/toolchain_build_mipsel/gcc-4.2.3/gcc
build=${original%/gcc}-final/gcc
for part in _fixdfdi _fixunsdfdi _floatdidf _floatundidf _divdi3 _moddi3 _umoddi3; do
    case $part in _float*|_fix*) extra= ;; *) extra='-fexceptions -fnon-call-exceptions';; esac
    set -- "$cc" -I. -I"$source" -I"$source/../include" -idirafter "$runtime/uClibc-0.9.29/include" \
           -DIN_GCC -D__GCC_FLOAT_NOT_NEEDED -Os -Dinhibit_libc -fPIC -g -DIN_LIBGCC2 "-DL$part" $extra
    "$@" -E "$source/libgcc2.c" > input.i
    sed -E '/^# [0-9]+ "/s|'"$source"'/|'"$original"'/|g; /^# 58 ".*\/longlong\.h"/s/^# 58 /# 45 /; /^# [0-9]+ "/s|'"$link"'//|'"$build"'//|' \
        input.i > "$part.i"
    "$@" -S "$part.i" -o - > "$part.s"
    printf '.hidden _%s\n' "$part" >> "$part.s"
    "$cc" -c "$part.s" -o "$part.o"
done
"$runtime/compiler/bin/mipsel-linux-uclibc-ar" rcs libgcc.a _clz.o _fixdfdi.o _fixunsdfdi.o _floatdidf.o _floatundidf.o _divdi3.o _moddi3.o _udivdi3.o _umoddi3.o
for n in dl m pthread; do ln -s "$runtime/guest/lib/lib$n.so.0" "lib$n.so";done
cp "$runtime/link/libc.so" .
