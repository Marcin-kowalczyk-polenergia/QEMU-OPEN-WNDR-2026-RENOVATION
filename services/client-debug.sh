#!/bin/bash
# SPDX-License-Identifier: MIT
# Keep the historical compiler's source locations in debug data.
set -euo pipefail
export LC_ALL=C
prefix=$(cd ../compiler && pwd)
unit=${1%.o}
[[ $unit =~ ^[[:alnum:]_]+$ && $1 == "$unit.o" ]] || exit 2
case ${PWD##*/} in
    polipo)
        original=/home/kaktus9/Desktop/SRC/ROUTER/COMPONENTS/polipo
        debug=$unit.i
        flags=(-Os -g -Wall -fno-strict-aliasing)
        pre=('-DLOCAL_ROOT="/usr/share/polipo/www/"' '-DDISK_CACHE_ROOT="/var/cache/polipo/"') ;;
    libevent-2.0.21-stable)
        original=/home/kaktus9/Desktop/SRC/TOR/CC/libevent-2.0.21-stable
        debug=$unit-pic0.i
        flags=(-g -O2 -Wall -fno-strict-aliasing -pthread -fPIC)
        pre=(-DHAVE_CONFIG_H -I. -I./compat -I./include -I./include -DPIC) ;;
    *) exit 2 ;;
esac
cc=$(cd ../compiler/bin && pwd)/mipsel-linux-uclibc-gcc
"$cc" "${flags[@]}" "${pre[@]}" -E "$unit.c" -o "$unit.raw"
sed -E '/^# [0-9]+ "/ {
    s|'"$prefix"'/bin/\.\./|/opt/hndtools-mipsel-linux-uclibc-4.2.3/bin/../|g
    s|'"$PWD"'//|'"$original"'//|g
    /\/bits\/stat[.]h"/ {s/^# 41 /# 43 /;s/^# 68 /# 70 /;s/^# 115 /# 175 /;}
    /\/rpc\/netdb[.]h"/ {s/^# 39 /# 42 /;s/^# 40 /# 43 /;}
}' "$unit.raw" > "$debug"
"$cc" "${flags[@]}" -c "$debug" -o "$1"
