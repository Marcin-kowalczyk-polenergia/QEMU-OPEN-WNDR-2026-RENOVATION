# Changes made for redistribution

## Panel

The title is **Wired Router 2026**. Marcin Kowalczyk hand-lettered the MMXXVI map for this edition. The [2014 artwork note](panel/artwork.txt) describes the earlier MMXIV map and the Internet and Attached Devices icons retained here. The wireless tile uses a separate drawing. Three linked routers replace the Tor logo. The panel retains the name Tor to identify the service it controls.

## Country lookups

This build leaves out the 2014 IPv4 and IPv6 country tables pending clarification of redistribution terms. The original startup helper still requests `/share/geoip` and `/share/geoip6` and may report missing files. Local country lookups are unavailable.
The bundled Tor 0.4.9.18 source release includes separate [IPFire](https://location.ipfire.org/) country tables dated 2 December 2026. Their headers credit the IPFire Project and specify [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The standalone build leaves those data files in the source directory.

## Factory settings

The wired profile replaces a vendor library and its table of 900 entries. It supplies 45 keys and an empty `os_version`. Explicit settings outside that profile are still stored. The factory listing is shorter.

## HTTPS certificates

The guest includes the [unmodified curl CA extract](https://curl.se/ca/cacert-2026-12-03.pem) from Mozilla's root list. It retains its upstream header and [MPL 2.0 terms](MPL-2.0.txt). The same file supplies the default roots for curl and OpenSSL.

## System libraries and tools

- The [math classifier](../system/uclibc/classify.c) replaces two files whose original permission terms were unclear. See the [library license](uclibc/COPYING.LIB).
- The [time client](../router/ntpclient/ntpclient.c) is based on Larry Doolittle’s source with its original notice and documented changes. The vendor copy lacked the earlier notice.
- The [RPC sources](../system/uclibc/rpc-files) come from GNU libc 2.13. Local code supplies the [program database reader](../system/uclibc/programs.c) and [IPv4 interface lookup](../system/uclibc/rpc-if.h). Keep the [GNU notices](uclibc/gnu-rpc.txt), [wire format credits](uclibc/gnu-wire.txt), [client and service credits](uclibc/gnu-service.txt) and [BusyBox notices](busybox/source-notices.txt).
- The [OpenSSL builds](links/SCOPE.md) omit the Broadcom UBSEC engine and its header. They use the GNU libc 2.35 RPC declarations.

## Source selections

The build uses the GNU binutils 2.17 and GCC 4.2.3 core source releases in `system/toolchain/`. Their license files are in the archives. The local binutils patch restores 4 KiB segment alignment for this guest.

The original Linux, uClibc and historical service archives are selections made on 29 December 2026 for this configuration. The e1000 patch is applied during the build. The uClibc archive omits the replaced sources. The GNU RPC inputs are under `system/uclibc/gnu/`. The service archives omit the Tor country tables and UBSEC files. Keep the original file headers, the accompanying notices and the local patches together.
