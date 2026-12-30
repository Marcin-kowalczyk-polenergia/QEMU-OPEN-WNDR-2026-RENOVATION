#!/bin/sh
# SPDX-License-Identifier: MIT
# Use GNU RPC in place of the old sources, retaining uClibc's public interface.
set -eu
libc=work/uClibc-0.9.29
while read -r dest from; do
    install -Dm644 "gnu/$from" "$libc/$dest"
done < rpc-files
cp programs.c "$libc/libc/inet/rpc/getrpcent.c"
cp rpc-if.h "$libc/libc/inet/rpc/"
for patchfile in rpc-gnu.patch rpc-wire.patch rpc-service.patch; do
    patch --batch --fuzz=0 -p1 -d "$libc" < "$patchfile"
done
