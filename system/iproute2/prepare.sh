#!/bin/sh
# SPDX-License-Identifier: MIT
set -eu
mkdir -p work/sys work/ip-obj work/tc-obj work/out
cp -R ../toolchain/linux-2.6.22 work/linux
cp -R support/linux-2.6.22/. work/linux/
sh ../toolchain/linux-headers.sh work/linux system-headers work/sys
while read -r name; do
    case $name in
        asm/*|linux/*|asm-generic/*) continue ;;
    esac
    install -Dm644 "../uclibc/work/uClibc-0.9.29/include/$name" "work/sys/$name"
done < system-headers
