#!/bin/sh
# SPDX-License-Identifier: MIT
set -eu
linux=$1
list=$2
system=$3
# Use the shipped Linux 2.6.22 header filter and the MIPS Kbuild selections.
gcc -O2 -D_POSIX_C_SOURCE=200112L -D_XOPEN_SOURCE=600 "$linux/scripts/unifdef.c" -o work/unifdef
sed -n '/^HDRSED /,/^$/p' "$linux/scripts/Makefile.headersinst" > work/filter.mk
printf '%s\n' 'filter:' '	$(HDRSED) < $(infile) > $(outfile)' >> work/filter.mk
while read -r path; do
    case $path in
        asm/*) input=asm-mips/${path#asm/} ;;
        linux/*|asm-generic/*) input=$path ;;
        *) continue ;;
    esac
    source=$linux/include/$input
    set -- "${source%/*}/Kbuild"
    case $input in asm-mips/*) set -- "$@" "$linux/include/asm-generic/Kbuild.asm" ;; esac
    rule=$(awk -v file="${input##*/}" '{for (i=3;i<=NF;i++) if($i==file)print $1}' "$@")
    case $rule in
        unifdef-y)
            work/unifdef -U__KERNEL__ < "$source" > work/filtered || test "$?" = 1
            source=work/filtered ;;
        header-y) ;;
        *) echo "Unexpected rule for $path" >&2; exit 1 ;;
    esac
    mkdir -p "$system/${path%/*}"
    MAKEFLAGS= make -s -f work/filter.mk filter infile="$source" outfile="$system/$path"
done < "$list"
