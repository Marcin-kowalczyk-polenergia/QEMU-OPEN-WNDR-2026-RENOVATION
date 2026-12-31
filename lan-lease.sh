#!/bin/sh
# SPDX-License-Identifier: MIT
# udhcpc hook for run.sh. QEMU needs the host's existing uplink and DNS.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
[ "${interface:-}" = wndr0 ] || exit 1
case "$1" in
    deconfig) exec ip -4 addr flush dev wndr0 scope global ;;
    bound|renew) ;;
    *) exit 0 ;;
esac

# Check the offered subnet, including wider and narrower routes on other links.
address=${ip:?}/${mask:?}
narrow=$(ip -4 route show table all root "$address")
wide=$(ip -4 route show table all match "$address")
other=$(printf '%s\n' "$narrow" "$wide" | sed -E '/^default /d; / dev wndr0( |$)/d')
if [ -n "$other" ]; then
    echo "Skipped $address on wndr0 due to a route conflict. Check 'nvram panel lan' in the console." >&2
    exit 1
fi

ip -4 addr replace "$address" brd + dev wndr0 valid_lft "${lease:?}" preferred_lft "$lease"
if [ "$1" = bound ]; then
    echo "Host on wndr0 at $address. Open http://${serverid:?}/ in your Linux browser." >&2
fi
