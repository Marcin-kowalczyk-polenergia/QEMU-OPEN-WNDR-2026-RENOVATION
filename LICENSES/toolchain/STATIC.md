# Router programs and their libraries

## Programs linked with glibc

Seven router programs and five service commands link the GNU C Library (glibc) from the installed MIPS cross compiler statically. The library is copyright Free Software Foundation, Inc. and the contributors listed in the applicable notices. The [GNU Lesser General Public License, version 2.1](LGPL-2.1.txt) or later applies, subject to the notices in individual files.

- Debian 13 uses [glibc 2.40](glibc-2.40-NOTICES.txt). Keep the Debian copyright records for [glibc](debian-glibc-copyright.txt) and the [GCC 14 runtime](debian-gcc-14-copyright.txt).
- Ubuntu 22.04 uses [glibc 2.35](glibc-2.35-NOTICES.txt). Keep the [Ubuntu copyright record](ubuntu-glibc-copyright.txt).

Both distributions retain an older version number in the first sentence of their glibc copyright files. Use the installed target package versions to select sources for a release.

The two management programs also contain GNU Nettle 3.8.1. This build uses the LGPL version 3 option on the selected dual-licensed files. Preserve the alternatives in the sources. See [LGPL version 3](../management/LGPL-3.0.txt), [GPL version 3](GPL-3.0.txt) and [the Nettle credits](../management/nettle-copyright.txt).

The sources in `router/libraries/` are the units and headers used from json-c 0.16-2 and Nettle 3.8.1-2, including their Debian changes and MIPS configuration headers. The local Makefile builds them with the same cross compiler as the programs. The C library and compiler runtime come from the installed cross toolchain. Check those versions when preparing distribution materials.

`lan-admin` and Tor both use [libevent 2.1.13](../management/libevent-LICENSE.txt). The rules in `services/libevent.mk` generate the MIPS headers and static libraries together. The Debian libevent credits in `LICENSES/management/` describe the earlier 2.1.12 selection.

### Service commands

The five service commands are `curl`, `openssl`, `tor`, `tor-resolve` and `tor-gencert`. Each has its own link step under `services/`. See the [service notices](../links/SCOPE.md).

### Router programs

| Program | Application and additional notices |
| --- | --- |
| `brctl` | [bridge-utils GPL v2](../bridge-utils/COPYING) and the original file headers. |
| `fw-source` | [libiptc GPL v2](../libiptc/COPYING) and the Netfilter credits. |
| `udhcpd` | [udhcp GPL v2](../udhcp/COPYING), [authors](../udhcp/AUTHORS) and credits in the files. The WAN client uses this same file. |
| `router-state` | Restoration terms below and the [Broadcom excerpts](../runtime/BROADCOM-NOTICE). |
| `router-wan-probe` | Restoration terms and the shared journal writer. |
| `router-control` | Restoration terms, Broadcom excerpts, [forwarding](../runtime/PORT-FORWARD-NOTICE), [routes](../runtime/STATIC-ROUTE-NOTICE), [json-c](../management/json-c-COPYING.txt) and GNU Nettle. |
| `lan-admin` | Restoration terms, [json-c](../management/json-c-COPYING.txt), [libevent](../management/libevent-LICENSE.txt) and GNU Nettle. |

Preserve upstream file headers, permissions, exclusions, source options and dated changes. The original contributions retain their [restoration](../MIT.txt), [project](../MIT-project.txt), [wired](../MIT-wired.txt) and [backup](../MIT-backup1.txt) notices. For the three GPL applications the combined application source is supplied under GPL version 2. Include the [library notices](../management/management-notices.txt) and package copyright files with the two management programs. They include additional permissions for material such as the queue and hash headers. Nettle’s headers include a separate rhash notice.

Preserve [GPL version 3](GPL-3.0.txt) with the [GCC Runtime Library Exception 3.1](GCC-runtime-exception-3.1.txt) for the applicable compiler runtime code. The exception is specific to the covered files and eligible compilation processes. Each application's terms above continue to apply.

## Programs linked with uClibc

Four smaller programs link the guest [uClibc](../uclibc/COPYING.LIB) and its startup files statically. Keep the [file notices](../uclibc/file-notices.txt) and applicable compiler runtime notices with them.

| Program | Application notices |
| --- | --- |
| `ntpclient` | [Original author and GPL version 2 terms](../ntpclient/README.2000_345) and the dated source changes |
| `vconfig` | Ben Greear’s source header and [GNU Library GPL version 2](../LGPL-2.0.txt) or later |
| `bzip2` | [bzip2 1.0.8 license](../bzip2-1.0.8/LICENSE) |
| `pci-irqs` | [Restoration license](../MIT.txt) |

The same source tree builds the shared guest libraries and loader. Their users include [BusyBox](../busybox/LICENSE), [iproute2](../iproute2/COPYING) (`ip`, `tc` and `q_netem.so`), [Privoxy and Wake-on-LAN](../links/SCOPE.md), `platform`, the [`nvram` command](../Broadcom-NVRAM.txt) and `librehost-nvram-shared.so`. The guest path `/lib/libgcc_s.so.1` is a symbolic link to `libc.so.0`.

## Changing a library

You may change the linked libraries, modify the work for your own use and reverse engineer it to debug those modifications. These permissions add no restrictions to the rights in each file. No signing key is needed.

In a [source checkout](../../README.md#build-from-source) matching the image, run these commands from the repository root.

```sh
make router
make -f router/link.mk
```

The second command relinks the seven router programs and four small utilities from `build/objects/` into `build/relinked/`. Use a new output directory each time you change the inputs, for example `OUT=build/another-link`.

- To replace just the panel's libevent, run `make -f router/link.mk LIBEVENT=/path/to/libevent.a OUT=build/panel-link build/panel-link/lan-admin`.
- For a set of replacement management libraries, pass `DEPS=/path/to/deps`. Make looks for `libjson-c.a`, `libnettle.a` and `libevent.a` in `usr/lib/mipsel-linux-gnu/` under that directory. The cross compiler still selects glibc.
- For a different glibc, pass `MIPS_CC=/path/to/mipsel-linux-gnu-gcc` configured for the replacement target library. For the five service commands, put the matching cross toolchain first on `PATH` and run `make -j4 curl tor openssl` in a fresh checkout. This rebuilds their libraries and executables.
- For the four small utilities, pass `UCLIBC=/path/to/uClibc` with `lib/libc.a`, `lib/crt1.o`, `lib/crti.o` and `lib/crtn.o` in the replacement tree. The default tree is `system/uclibc/work/uClibc-0.9.29`.

To put a source change into the guest, rebuild the affected targets with the replacement libraries and run `make ramdisk`. The separate relink directory leaves the original build outputs intact.

## Distributing a binary release

Keep the notices, complete matching source, local changes, build scripts and installation instructions available alongside the image. Include the application sources needed to rebuild and relink the programs. The project tree contains the uClibc and Nettle sources. The cross compiler supplies glibc separately.

For a Debian build, check the target packages on the build machine with `dpkg-query -W libc6-mipsel-cross libc6-dev-mipsel-cross`. Publish the corresponding glibc source, Debian packaging and applicable cross-build patches and rules with the release. Identify the matching source tag and compiler version in the release notes.
