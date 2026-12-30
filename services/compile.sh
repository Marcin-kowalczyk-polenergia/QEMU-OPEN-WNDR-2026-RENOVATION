#!/bin/bash
# SPDX-License-Identifier: MIT
# Compile one object using the flags for its source release.
set -euo pipefail
export LC_ALL=C
cc=$1/compiler/bin/mipsel-linux-uclibc-gcc
root=$1
family=$2
obj=$3
name=${obj##*/}
source=${name%.o}.c
sub=${obj%/*}
case "$family" in
    WW|JUNE|FEB)
        inc=(-I.. -I../.. -I../modes -I../asn1 -I../evp -I../../include)
        flags=(-DOPENSSL_THREADS -D_REENTRANT -O)
        if [[ $family == WW ]]; then
            cd "$root/ww/openssl"
            flags=(-fPIC -DOPENSSL_THREADS -D_REENTRANT -DDSO_DLFCN -DHAVE_DLFCN_H \
            -DOPENSSL_NO_KRB5 -DL_ENDIAN -DTERMIO -O3 -fomit-frame-pointer \
            -Wall -DSHA1_ASM -DMD5_ASM -DRMD160_ASM)
            inc=(-I.. -I../.. -I../../include)
        elif [[ $family == JUNE ]]; then cd "$root/june"
        else cd "$root/new/openssl-1.0.1c"; fi
        case "$sub" in
            crypto) inc=(-I. -I.. -I../include) ;;
            ssl) inc=(-I../crypto -I.. -I../include) ;;
            engines) inc=(-I../include) ;;
            engines/ccgost) inc=(-I../../include) ;;
            apps) inc=(-DMONOLITH -I.. -I../include) ;;
        esac
        if [[ $obj == crypto/engine/eng_all.o ]]; then
            flags+=(-DOPENSSL_NO_HW_UBSEC)
        fi
        cd "$sub"
        "$cc" "${inc[@]}" "${flags[@]}" -c -o "$name" "$source" ;;
    CURL)
        cd "$root/ww/curl-7.23.1/source/$sub"
        inc=(-DHAVE_CONFIG_H -I../include/curl -I../include -I../lib)
        if [[ $sub == src ]]; then
            inc+=(-I../src)
            case "$source" in strtoofft.c|strdup.c|rawstr.c|nonblock.c) source=../lib/$source ;; esac
        fi
        "$cc" "${inc[@]}" -isystem "$root/headers" -isystem "$root/headers/openssl" \
            -Os -O2 -DBCMWPA2 -DRESTART_ALL_PROCESSES -D__CONFIG_USBAP__ \
            -DBCMQOS -DBCMWPS -D__CONFIG_EMF__ -DPHYMON -DSUPPORT_REMOTE_HTTPS \
            -DINCLUDE_5G_AUTO_CHANNEL -DOPENDNS_PARENTAL_CONTROL -DU12H189 -DWNDR4500REV -DWNDR4500v2 \
            -DMULTIPLE_SSID -DENABLE_ML -DBCM53125 -DCONFIG_RUSSIA_IPTV -DINCLUDE_UCP \
            -DDLNA -DHTTP_ACCESS_USB -DSAMBA_ENABLE -DUSB_NEW_SPEC -DINCLUDE_WIFI_BUTTON \
            -DINCLUDE_USB_LED -DINCLUDE_DUAL_BAND -DSINGLE_FIRMWARE -DINCLUDE_GET_ST_CHKSUM -DUNIFIED_STR_TBL \
            -DFIRST_MTD_ROTATION -DWIFI_ON_OFF_SCHE -DAUTO_CONN_24HR -DIGMP_PROXY -DAP_MODE \
            -D__CONFIG_IGMP_SNOOPING__ -DLINUX26 -DINCLUDE_IPV6 -DPRESET_WL_SECURITY -DNEW_BCM_WPS_IPC \
            -DINCLUDE_AFP -DPLC -Os -DLINUX26 -g0 \
            -Wno-system-headers -c -o "$name" "$source" ;;
    *) exit 2 ;;
esac
