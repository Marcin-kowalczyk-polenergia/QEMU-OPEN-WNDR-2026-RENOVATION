#!/bin/bash
# SPDX-License-Identifier: MIT
# Create a development include tree from the two preceding source builds.
set -euo pipefail
export LC_ALL=C
[[ $# == 1 && $1 =~ ^/[a-zA-Z0-9_./+-]+$ ]] || exit 2
runtime=$PWD/system/uclibc/work
dest=$1/compiler
mkdir -p "$dest/mipsel-linux-uclibc"
cp -al "$runtime/compiler/bin" "$runtime/compiler/libexec" "$runtime/compiler/lib" "$dest/"
inc=$dest/include
mkdir -p "$inc/linux"
ln -s ../include "$dest/mipsel-linux-uclibc/sys-include"
for h in sysctl kernel; do
    "$runtime/unifdef" -U__KERNEL__ < "services/$h.h" > "$dest/$h.filtered" || test $? = 1
    MAKEFLAGS= make -s -f "$runtime/filter.mk" filter infile="$dest/$h.filtered" outfile="$inc/linux/$h.h"
done
# Select the development headers used by these releases.
while IFS=$'\t' read -r name origin; do
    [[ $name == path ]] && continue
    file=$dest/$name
    mkdir -p "${file%/*}"
    case $origin in
        gcc|filtered) test -f "$file" ;;
        history) cp "services/${name##*/}" "$file" ;;
        routing) cp "system/iproute2/work/sys/${name#include/}" "$file" ;;
        runtime) cp "$runtime/compiler/$name" "$file" ;;
        uclibc) cp "$runtime/uClibc-0.9.29/$name" "$file" ;;
        *) exit 2 ;;
    esac
done < services/system-headers
