# Network services

## 2026 renovation

The source checkout includes the release archives in `services/src/`, the Wake-on-LAN source in `services/wol/` and the build rules and patches in `services/`.

| Program | Sources and notices |
| --- | --- |
| `privoxy` | [Privoxy 4.2.0](../privoxy/LICENSE) under GPL version 2 or later, [authors](../privoxy/AUTHORS) and [PCRE2 10.50](../pcre2/LICENCE.md). The MIPS changes are in `privoxy.patch`. The browser handles TLS. |
| `wol` | Christopher Chan-Nui’s Wake-on-LAN utility, [GPL version 2](../wol/COPYING) or later. |
| `openssl` | [OpenSSL 3.5.10](../openssl/LICENSE.txt), [authors](../openssl/AUTHORS.md) and [acknowledgements](../openssl/ACKNOWLEDGEMENTS.md). |
| `curl` | [curl 8.24.0](../curl/COPYING-8.24.0), OpenSSL and [zlib 1.4](../zlib/LICENSE). See `curl-linux.patch` for the cross-build change. |
| `tor` | [Tor 0.4.9.18 and bundled components](../tor/Tor-0.4.9.18.txt), OpenSSL, zlib and [libevent 2.1.13](../management/libevent-LICENSE.txt). |
| `tor-resolve`, `tor-gencert` | The same Tor source and notices. The certificate tool also uses OpenSSL. See `tor-mips.patch` for the changes to the Tor sources. |

See the [library and toolchain notes](../toolchain/STATIC.md) for the MIPS runtime and the [certificate note](../LICENSING-CHANGES.md#https-certificates) for the trust store.

## Historical service builds

The following records refer to the [2014 restoration](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2014-RESTORATION/tree/v1.0.0), which used different versions and link options.

| Files | Source and notices to keep |
| --- | --- |
| `sbin/curl` | [curl 7.23.1 permission text](../curl/COPYING) and original file headers. Keep the WW flags and two CA-path edits. Its 45 selected library members are included in curl itself. Both 0.9.7f libraries are shared dependencies. |
| `lib/libcrypto.so.0.9.7` and `lib/libssl.so.0.9.7` | [Historical 0.9.7f terms](../curl/OpenSSL-0.9.7f.txt) and [acknowledgments](../curl/acknowledgments.txt). The UBSEC engine and its header are excluded. Preserve the WW build date. |
| `usr/bin/openssl` | The June 2013 1.0.1c sources and headers, [OpenSSL and SSLeay terms](../tor/OpenSSL-1.0.1c.txt), [acknowledgments](../tor/acknowledgments.txt), [credits](../tor/OpenSSL-credits.txt), [DES](../tor/DES.txt), [Blowfish](../tor/Blowfish.txt) and additional credits below. |
| `usr/sbin/tor` | [Tor 0.2.4.21](../tor/Tor-0.2.4.21.txt), [hash table](../tor/ht.txt), [queue](../tor/tor_queue.txt), [curve implementation](../tor/curve25519-donna.txt) and the preceding 1.0.1c notices. Use the February 2014 OpenSSL inputs. Retain the distinct [libevent](../runtime/libevent-2.0.21-stable-notices.txt) and [zlib](../runtime/zlib-1.2.8-notices.txt) records. |
| `usr/sbin/tor-gencert` | Tor sources, file credits, February 2014 crypto archive, 1.0.1c notices and the shared zlib record. Its link extracts two `libor-crypto` and six `libor` members. It opens the SSL archive without extracting an SSL member. |
| `usr/sbin/tor-resolve` | Tor sources, Tor terms and header credits. Six `libor` objects plus the main object and compiler support. No OpenSSL archive, libevent or zlib in this link. Keep the full set of applicable credits with the source distribution. |

For the two old OpenSSL series, follow the [upstream policy for releases before 3.0](https://openssl-library.org/source/license/) and the [historical text](https://spdx.org/licenses/OpenSSL.html). Both the OpenSSL and original SSLeay conditions apply. Keep the redistribution notices, disclaimers, acknowledgments, naming and advertising conditions. The two versions have separate original texts. Preserve the terms on source files left out of a particular executable if distributing their source. Keep all original authorship, upstream copyright statements and dates. The project MIT terms apply to its original build scripts here.

### Additional notices for the 2014 builds

Keep both OpenSSL licenses and the original source headers. [Contributors.txt](Contributors.txt) includes nCipher’s interface terms, credits for KTH, KISA and Patrick Powell, contributions from Sun and Nokia, and BSD credits for the cryptodev interface.

The [DES driver interface](Oracle-RPC.txt) and [RPC database interface](Oracle-netdb.txt) come from GNU libc 2.35. Retain the Oracle notices with the source and redistribution materials.

Keep the [Linux 2.6.22 terms](linux-2.6.22-COPYING), [startup source terms](../helpers/crt1.S.txt), [MIPS definitions](../helpers/sgidefs.h.txt), [compiler notices](../uclibc/gcc-libgcc2.c.txt), [GCC startup notices](../uclibc/gcc-crtstuff.c.txt) and [uClibc terms](../uclibc/COPYING.LIB) with the corresponding sources.
