#!/bin/sh
# SPDX-License-Identifier: MIT
# Link, but never execute, three target programs. A broken compiler must fail the build.
set -eu
export LC_ALL=C
temp=$(mktemp -d build/probe.XXXXXXXX)
trap 'rm -rf -- "$temp"' EXIT
trap 'exit 1' HUP INT TERM
for name in getrandom arc4random arc4random_buf; do
    case $name in
        getrandom) body='int main(void){unsigned char b;return getrandom(&b,1,0)!=1;}' ;;
        arc4random) body='extern uint32_t arc4random(void);int main(void){return (int)arc4random();}' ;;
        arc4random_buf) body='extern void arc4random_buf(void*,size_t);int main(void){unsigned char b;arc4random_buf(&b,1);return b;}' ;;
    esac
    printf '%s\n' '#include <stdint.h>' '#include <stddef.h>' '#include <sys/random.h>' "$body" > "$temp/probe.c"
    if "$@" -march=mips32 -mabi=32 -static -std=gnu99 -O0 -fno-builtin \
            "$temp/probe.c" -o "$temp/probe" > "$temp/link.log" 2>&1; then
        continue
    fi
    if [ "$name" = getrandom ] || ! grep -Eq "undefined reference to .${name}'" "$temp/link.log" ||
       grep 'undefined reference' "$temp/link.log" | grep -Evq "undefined reference to .${name}'"; then
        cat "$temp/link.log" >&2
        echo "Target link failed for $name" >&2
        exit 1
    fi
    printf '#define WNDR_NEED_%s 1\n' "$(printf %s "$name" | tr '[:lower:]' '[:upper:]')"
done
