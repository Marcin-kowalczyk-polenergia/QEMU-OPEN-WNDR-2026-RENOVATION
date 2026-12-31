# Static programs for the router

## Programs linked with glibc

The eight router programs in the table below use the GNU C Library from the installed MIPS cross compiler. The library is copyright Free Software Foundation, Inc. and the contributors listed in the applicable notices. The [GNU Lesser General Public License, version 2.1](LGPL-2.1.txt) or later applies, subject to the notices in individual files.

- Debian 13 uses [glibc 2.40](glibc-2.40-NOTICES.txt). Keep the Debian copyright records for [glibc](debian-glibc-copyright.txt) and the [GCC 14 runtime](debian-gcc-14-copyright.txt).
- Ubuntu 22.04 uses [glibc 2.35](glibc-2.35-NOTICES.txt). Keep the [Ubuntu copyright record](ubuntu-glibc-copyright.txt).

Both distributions retain an older version number in the first sentence of their glibc copyright files. Use the installed target package versions to select sources for a release.

The two management programs also contain GNU Nettle 3.8.1. This build uses the LGPL version 3 option on the selected dual-licensed files. Preserve the alternatives in the sources. See [LGPL version 3](../management/LGPL-3.0.txt), [GPL version 3](GPL-3.0.txt) and [the Nettle credits](../management/nettle-copyright.txt).

The sources in `router/libraries/` are the units and headers used from json-c 0.16-2 and Nettle 3.8.1-2, including their Debian changes and MIPS configuration headers. The local Makefile builds them with the same cross compiler as the programs. The C library and compiler runtime come from the installed cross toolchain. Check those versions when preparing distribution materials.

`lan-admin` and Tor both use [libevent 2.1.13](../../services/src/libevent-2.1.13-stable.tar.gz). The [build rules](../../services/libevent.mk) generate the MIPS headers and static libraries together. The Debian libevent credits in `LICENSES/management/` describe the earlier 2.1.12 selection.

### Service commands

The 2026 `curl`, `openssl`, `tor`, `tor-resolve` and `tor-gencert` commands also link the MIPS toolchain's glibc statically. Their build rules and archives live in [services](../../services/). They are separate from the router objects handled by `router/link.mk`. To change the service libraries, rebuild the affected [components](../../README.md#rebuild-one-service) from source with the replacement libraries and matching toolchain. See the [service notices](../links/SCOPE.md).

## Which terms go with each program

| Program | Application and additional notices |
| --- | --- |
| `boa-local` | [Boa GPL v2](../boa/Gnu_License), [credits](../boa/CREDITS), [Flex](../boa/Flex-COPYING.txt). Retain the Bison 3.8.2 special exception in both parser outputs and the original source options. |
| `brctl` | [bridge-utils GPL v2](../bridge-utils/COPYING) and the original file headers. |
| `fw-source` | [libiptc GPL v2](../libiptc/COPYING) and the Netfilter credits. |
| `udhcpd` | [udhcp GPL v2](../udhcp/COPYING), [authors](../udhcp/AUTHORS) and credits in the files. The WAN client uses this same file. |
| `router-state` | Restoration terms below and the [Broadcom excerpts](../runtime/BROADCOM-NOTICE). |
| `router-wan-probe` | Restoration terms and the shared journal writer. |
| `router-control` | Restoration terms, Broadcom excerpts, [forwarding](../runtime/PORT-FORWARD-NOTICE), [routes](../runtime/STATIC-ROUTE-NOTICE), [json-c](../management/json-c-COPYING.txt) and GNU Nettle. |
| `lan-admin` | Restoration terms, [json-c](../management/json-c-COPYING.txt), [libevent](../management/libevent-LICENSE.txt) and GNU Nettle. |

Preserve upstream file headers, permissions, exclusions, source options and dated changes. The original contributions retain their [restoration](../MIT.txt), [project](../MIT-project.txt), [wired](../MIT-wired.txt) and [backup](../MIT-backup1.txt) notices. For the four GPL applications the combined application source is supplied under GPL version 2. Include the [library notices](../management/management-notices.txt) and package copyright files with the two management programs. They include additional permissions for material such as the queue and hash headers. Nettle’s headers include a separate rhash notice.

Preserve [GPL version 3](GPL-3.0.txt) with the [GCC Runtime Library Exception 3.1](GCC-runtime-exception-3.1.txt) for the applicable compiler runtime code. The exception is specific to the covered files and eligible compilation processes. Each application's terms above continue to apply.

## Programs linked with uClibc

Four smaller programs use the guest [uClibc](../uclibc/COPYING.LIB) and its startup files. Keep the [file notices](../uclibc/file-notices.txt) and applicable compiler runtime notices with them.

| Program | Application notices |
| --- | --- |
| `ntpclient` | [Original author and GPL version 2 terms](../ntpclient/README.2000_345) and the dated source changes |
| `vconfig` | Ben Greear’s source header and [GNU Library GPL version 2](../LGPL-2.0.txt) or later |
| `bzip2` | [bzip2 1.0.6 license](../bzip2-1.0.6/LICENSE) |
| `pci-irqs` | [Restoration license](../MIT.txt) |

## Changing a library

The project permits changing the linked libraries, modifying the work for your own use and reverse engineering to debug those modifications. These permissions add no restrictions to the rights in each file. After `make router`, run `make -f router/link.mk DEPS=/path/to/sysroot` from the repository root to relink the objects in `build/objects` with alternate libraries. The new programs go in `build/relinked`. Use a fresh output directory with `OUT=build/another-link` when switching libraries. Keep the corresponding sources, changes and build instructions with the object set. No signing key is needed to relink these programs.

To relink only the panel with a compatible libevent archive, run `make -f router/link.mk LIBEVENT=/path/to/libevent.a OUT=build/panel-link build/panel-link/lan-admin`. With a separate `DEPS` tree the default archive is `usr/lib/mipsel-linux-gnu/libevent.a` under that tree.

For the four small utilities, set `UCLIBC=/path/to/uClibc` on that relink command to select a rebuilt library with its `lib/libc.a` and startup objects. The default tree is `system/uclibc/work/uClibc-0.9.29`.

Before distributing an image, check its actual files, notices, build and installation materials, the terms of distribution and access to the matching source package.
