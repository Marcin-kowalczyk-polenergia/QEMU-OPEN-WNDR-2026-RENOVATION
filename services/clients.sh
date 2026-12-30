#!/bin/bash
# SPDX-License-Identifier: MIT
# The installed libevent and the one used by Tor have different debug paths.
set -euo pipefail
R=$2
dst=$R/clients
mkdir -p "$dst"/{helpers,polipo,wol}
cp -al "$R/compiler" "$dst/compiler"
inc=$dst/compiler/include
for h in net/ethernet.h net/if_arp.h netinet/ether.h netinet/if_ether.h netpacket/packet.h regex.h sys/sysinfo.h; do
    install -Dm644 "system/uclibc/work/uClibc-0.9.29/include/$h" "$inc/$h"
done
install -Dm644 system/iproute2/work/sys/linux/if_ether.h "$inc/linux/if_ether.h"
cp -R "$R/new/libevent-2.0.21-stable" "$dst/"
tar -C "$dst/polipo" --no-same-owner --strip-components=1 -xf "$1/polipo.tar.gz"
tar -C "$dst" --no-same-owner -xf "$1/zlib-1.2.3.tar.gz"
cd "$dst/zlib-1.2.3"
sed '/HAVE_UNISTD_H/s%0%1%' zconf.in.h > zconf.h
