# Changes made for redistribution

The older MIT notices describe the individual source kits they came with. References to excluded files in those notices apply to those kits. For the contents of the current router, see the [program and library list](toolchain/STATIC.md) and [network services](links/SCOPE.md#2026-renovation).

## Panel

The **Wired Router 2026** panel uses the MMXXVI version of `router/www/img/HackThePlanet.png`. Marcin Kowalczyk drew the lettering on this map and on the earlier MMXIV map. The [artwork grant](panel/artwork.txt) covers his contributions to both maps and the Internet and Attached Devices icons. Keep the [MIT notice](MIT-project.txt), the embedded color profile and the [Skia credit](panel/Skia.txt) with the artwork.

The wireless tile uses a separate drawing. Three linked routers replace the Tor logo. The panel uses the name Tor to identify the service it controls. The [thesis and diagram](../docs/2014-thesis.md) document the original interface and have separate rights.

## Country lookups

The 2014 startup helper and its country lookups have been retired. The bundled Tor 0.4.9.18 source release includes separate [IPFire](https://location.ipfire.org/) country tables dated 2 December 2026. Their headers credit the IPFire Project and specify [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The country tables remain in the source archive and are omitted from the router image.

## Factory settings

The wired profile replaces a vendor library and its table of 900 entries. `router/nvram/defaults.inc` lists the factory defaults, including an empty `os_version`. The router can still store additional settings.

## HTTPS certificates

The guest includes the [unmodified curl CA extract](https://curl.se/ca/cacert-2026-12-03.pem) from Mozilla's root list. It retains its upstream header and [MPL 2.0 terms](MPL-2.0.txt). The same file supplies the default roots for curl and OpenSSL.

## System libraries and tools

- The math classifier in `system/uclibc/classify.c` replaces two files whose original permission terms were unclear. See the [library license](uclibc/COPYING.LIB).
- The time client in `router/ntpclient/ntpclient.c` is based on Larry Doolittle’s source with its original notice and documented changes. The vendor copy lacked the earlier notice.
- The RPC sources listed in `system/uclibc/rpc-files` come from GNU libc 2.13. Local code in that directory supplies the program database reader (`programs.c`) and IPv4 interface lookup (`rpc-if.h`). Keep the [GNU notices](uclibc/gnu-rpc.txt), [wire format credits](uclibc/gnu-wire.txt), [client and service credits](uclibc/gnu-service.txt) and [BusyBox notices](busybox/source-notices.txt).
- The [NVRAM command](Broadcom-NVRAM.txt) and [web configuration excerpts](runtime/BROADCOM-NOTICE) carry Broadcom’s original permission notices.

## Source selections

The build uses the GNU binutils 2.17 and GCC 4.2.3 core source releases in `system/toolchain/`. Their license files are in the archives. The local binutils patch restores 4 KiB segment alignment for this guest.

The Malta archive in `kernel/` contains the Linux 6.1.197 sources selected on 31 December 2026 for this configuration. The build applies `kernel/e1000-tso-tx-bytes.patch` to correct transmit byte accounting. Keep the [Linux terms](kernel/COPYING) and the license texts in `LICENSES/kernel/LICENSES/` with the sources.

The uClibc 0.9.29 selection of 29 December 2026 omits the replaced sources. The GNU RPC inputs are under `system/uclibc/gnu/`. OpenSSL 3.5.10 is bundled without its test directory. Keep the original file headers, the accompanying notices and the local patches together.
