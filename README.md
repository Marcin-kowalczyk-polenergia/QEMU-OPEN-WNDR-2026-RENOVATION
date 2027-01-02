# Open WNDR 2026 — Wired Router for QEMU

Open WNDR runs on QEMU’s MIPS Malta board with one WAN port and four bridged LAN ports. A separate 32 MiB disk stores your settings. The guest has no wireless radios.

In 2014 I wanted to use Tor in one browser while everyone else on the LAN carried on as usual. That’s still how it works. The switch on the Home page starts Tor and Privoxy. You choose which applications use the proxy.

**Technical considerations**

Open WNDR retains several components from the 2014 restoration. The images are built for QEMU and are incompatible with physical routers.

The management panel uses plain HTTP. Every fresh installation starts with the same factory password, which you can change.

Only traffic sent through the proxy uses Tor. Other traffic follows its usual route. Anonymity also depends on how each application is configured and used.

[Run the router](#run-the-router) · [Use Tor](#use-tor-in-one-application) · [Build from source](#build-from-source) · [Connect LAN clients](#connect-lan-clients) · [Explore the source](#source-tree) · [Licenses](#licenses)

<img src="docs/router-status.png" width="720" alt="The Advanced tab shows the LAN address, the WAN lease and both wireless radios switched off.">

*Router Status in Chromium on an isolated test network. The guest serves the panel at 192.168.1.1 and has a WAN lease of 172.20.8.15.*

## What's original?

I’m grateful to **Dr Tomasz Kaszuba** for supervising my 2014 engineering thesis at PJWSTK in Warsaw. [An English guide to the Polish thesis](docs/2014-thesis.md) traces the design from the dashboard to the running services.

My March 2014 build for the NETGEAR WNDR4500v2 was based on firmware **V1.0.0.42_1.0.25**. The five C programs I wrote in 2013 and 2014 to start, stop and monitor Tor are in the [2014 tree](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2014-RESTORATION/tree/v1.0.0/services/helpers). I kept the comments, including this warning about mixing versions.

> Sorry, but to go forward you must leave the past behind
>
> — `V2tor-monitor.c`, 16 March 2014

The [2014 restoration](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2014-RESTORATION) moved the project from Broadcom hardware to QEMU. In this edition Linux 6.1.197 handles IPv4 routing and NAT, and Privoxy takes Polipo’s place.

Where I couldn't confirm permission to redistribute a vendor component, I used an open-source alternative. The 2014 restoration used Boa in place of the original `httpd`. In this edition, `lan-admin` handles sign-in and serves the pages directly. It runs as an unprivileged user on the LAN bridge. A private launcher (`router/management/workers.h`) starts the existing status readers and settings controller inside the guest. The panel URLs stay the same.

I kept the familiar Basic and Advanced tabs and rewrote much of the web interface, including the live status displays and settings forms. New management code handles DHCP, port forwarding, static routes and backups.

The Tor switch is still on the home page, right where I put it in 2014. For [licensing reasons](LICENSES/LICENSING-CHANGES.md#panel), I replaced the original banner and several dashboard icons. I drew the MMXIV lettering for the restoration and MMXXVI for this edition. Three linked routers stand in for the Tor logo.

## Run the thesis in GNS3

[Four GNS3 labs](labs/gns3/README.md) recreate the original two-cable test bench, explore a missing return route, try an optional Internet uplink and trace address translation through three Open WNDRs. Three labs run offline. The Internet lab includes a Firefox node for opening the panel and trying video playback through the router. [Build the projects](labs/gns3/README.md#build) from this checkout or the v1.0.0 kit.

## Run the router

On Debian or Ubuntu, install the runtime tools once.

```sh
sudo apt install qemu-system-mips e2fsprogs util-linux iproute2 udhcpc
```

- **Ready to run.** Extract `wndr-2026-runtime.tar.gz` from [GitHub Releases](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2026-RENOVATION/releases) into a new directory. Open a terminal in the folder containing `run.sh`. The archive includes `vmlinux`, `router.cpio` and a fresh 32 MiB settings disk at `local/state.ext4`.
- **From source.** If you cloned the repository or downloaded GitHub's source archive, [build the images](#build-from-source) and run `./create-disk.sh` once in the checkout. Use a separate directory for each edition so the 2014 and 2026 routers have their own disks.

Start the router as a regular user. The launcher uses `sudo` to create a temporary TAP on LAN1 and run the host's DHCP client. QEMU runs as your user. The host keeps its usual default route and DNS.

```sh
./run.sh
```

For the serial console alone, use `./run.sh --console`. This skips the host LAN connection and the sudo prompt.

For browser access, leave the terminal open. When the router assigns an address to the host, open the panel URL printed in the terminal. With factory settings it's <http://192.168.1.1/>. On WSL 2, use Linux Firefox in the same distribution.

The terminal is the router's serial console. Press **Ctrl+C** to interrupt a command such as `ping`. To shut down, type `poweroff` or `halt` at the guest prompt and wait for QEMU to exit.

The factory username is `admin` and the password is `password`. To change it, open **Advanced → Administration → Set Password**.

### Try it from both sides

1. In **Advanced → Setup → LAN Setup**, change only **Device Name** to `LabRouter`. Click **Apply** and confirm.
2. At the router's `#` prompt, type `nvram panel lan`. The first line should now begin with `LabRouter`. Try `nvram panel stats` for traffic counters or `cat /proc/sys/kernel/osrelease` for the running kernel version.
3. Type `poweroff` in the guest and wait for QEMU to exit. Run `./run.sh` again and check the name in Firefox.

### Use Tor in one application

Tor is off at boot. On **Basic → Home**, click the green check mark under the three linked routers and confirm. During startup, Home shows Tor’s bootstrap percentage, phase, and any reported warning reason and count. Wait for **Tor circuit ready** before using the proxy.

Home waits at least five seconds after each reply. It waits ten seconds if the bootstrap percentage stays the same or a read fails, and fifteen seconds once ready or stopped. **Last Tor report** marks an earlier reading while Home retries. For a fresh reading at any time, run `nvram panel tor` at the router prompt.

Set the proxy in the application you want to use. With factory settings, choose one of these options.

| Application setting | Router address | Port |
| --- | --- | --- |
| HTTP and HTTPS proxy via Privoxy | `192.168.1.1` | `9049` |
| SOCKS5 with proxy DNS | `192.168.1.1` | `9048` |

Exclude the router's LAN address so you can still open the panel. Privoxy passes hostnames to Tor and leaves HTTPS encryption to the browser. If Tor cannot connect, Privoxy reports the error without retrying over the direct connection. Other applications keep their usual route. To go back to ordinary browsing, clear the proxy setting in that application and turn Tor off with the red cross.

At the router prompt, `nvram panel tor on` and `nvram panel tor off` operate the same switch. An `OK` after startup means both services are listening. Tor still has to build a circuit.

Run `nvram panel tor` for Tor’s own status lines, including bootstrap, circuit, directory and network state. You can start `nvram panel tor watch` before enabling Tor. It prints changes until you press **Ctrl+C**. Warnings can include relay addresses and identities. Check those lines before sharing them. For a short overview, use `nvram panel status`.

Run `nvram panel tor circuits` at the console to see the current paths in hop order. Each circuit shows its ID, state, purpose and counts of open and pending streams. Relay names include the first eight characters of their fingerprints. For an onion service, `HS_CLIENT_REND` identifies the client’s rendezvous circuit and `HSCR_JOINED` means the two sides have joined.

To follow one site, run `nvram panel tor circuits check.torproject.org` while the page loads. The filter matches the host Tor currently reports, which can be an IP address. This is a snapshot. A stream can close before you run the command.

### Connections

The [launcher](run.sh) starts QEMU with outbound IPv4 by default. These examples show access from the host. You can [connect clients](#connect-lan-clients) on any of the four LAN ports in either WAN mode. Warnings about disconnected hubs are normal for unused ports.

| Host command | Host access | WAN |
| --- | --- | --- |
| `./run.sh` | Browser and console | Connected |
| `./run.sh --offline` | Browser and console | Disconnected |
| `./run.sh --console` | Console only | Connected |
| `./run.sh --console --offline` | Console only | Disconnected |

<details>
<summary>Startup problems, WSL and address conflicts</summary>

The host connection needs a writable `/dev/net/tun`. The router assigns the host a DHCP lease on `wndr0`. The [lease script](lan-lease.sh) applies the address and subnet only. The host keeps its default route and DNS because QEMU uses that connection for the WAN.

If the panel does not open, check `nvram panel lan` in the guest and `ip -4 addr show wndr0` on the host. With factory settings, `ip route get 192.168.1.1` should show `dev wndr0` and the leased source address. Exclude the router address from any browser proxy.

If the offered subnet overlaps an existing Linux route, the host skips that address and the console stays available. Check for overlap with your home network or VPN, including the Windows side of WSL. Use `nvram panel help` for `lan set`. After changing subnets, power off and run `./run.sh` again for a new lease.

If you disabled LAN DHCP, use `./run.sh --console` to turn it back on or supply a TAP with your own static address using `./run.sh --lan1=tap:mytap`. Only the automatic host connection needs `udhcpc`.

The temporary TAP is `wndr0` for the host and `wndrN` for a bridge on LAN N. If a session is interrupted, confirm QEMU has stopped and the TAP belongs to this session before removing it, for example with `sudo ip tuntap del dev wndr0 mode tap`.

</details>

<details>
<summary>The Internet tile says UNVERIFIED</summary>

The tile checks for ICMP echo replies. TCP can still work without them. After DHCP finishes, run `ip route` and `nvram panel status` in the guest. With the default WAN, look for `default via 172.20.8.1 dev eth1` and `IPv4 forwarding on`. The route can appear first.

</details>

### Saved settings

The panel saves changes when you apply them. After a direct `nvram set`, use `nvram commit`. The rest of the filesystem starts fresh on each boot.

Use **Advanced → Administration → Backup Settings** to move network settings between emulated routers. Restoring a backup keeps the receiving router's password. Backups from physical hardware are incompatible.

To keep the login too, power off the router and copy its 32 MiB disk at `local/state.ext4`. Keep the disk and backups private. To start over, move the disk somewhere safe and run `./create-disk.sh` again. It refuses to overwrite an existing disk.

## Build from source

Use x86-64 Linux and a case-sensitive path without spaces. On WSL 2, build under your Linux home directory.

On Debian 13 or Ubuntu 22.04, install the [runtime tools](#run-the-router) if you plan to boot the router here. Install the build packages below and run Make from the repository root. Ubuntu supplies the MIPS packages in Universe.

```sh
sudo apt install build-essential binutils gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu \
  libc6-dev-mipsel-cross flex bison bc m4 perl autoconf file patch tar gzip xz-utils bzip2 \
  libelf-dev libssl-dev zlib1g-dev
make -j4
```

Once those packages are installed, the build runs offline. The system MIPS compiler builds Linux and the router programs. For uClibc, BusyBox 1.7.2, Privoxy and Wake-on-LAN, Make builds the older cross compiler from the included binutils 2.17 and GCC 4.2.3 sources. No vendor SDK or firmware download is required.

Make writes `build/vmlinux` and `build/router.cpio`. Run `./create-disk.sh` once for a new router, then use `./run.sh` on every boot. You can also [install a standalone copy](#install-a-standalone-copy) outside the checkout.

### Rebuild one service

Run `make -j4 services` for the full group or `make -j4 privoxy` for the HTTP proxy alone. When you are ready to try a change in QEMU, run `make -j4 ramdisk`. The kernel and settings disk stay in place.

On Debian and Ubuntu the `autoconf` package provides both `autoconf` and `autoheader` for the Privoxy build.

The first run builds the local MIPS toolchain if needed. Start in a clean source checkout, since a copied compiler can still refer to the directory where it was built.

The `privoxy` target produces `build/proxy/privoxy` for the guest. The rules in `services/privoxy.mk` use the bundled [Privoxy 4.2.0](https://deb.debian.org/debian/pool/main/p/privoxy/privoxy_4.2.0.orig.tar.gz) and [PCRE2 10.50](https://github.com/PCRE2Project/pcre2/releases/tag/pcre2-10.50) sources. The proxy uses IPv4 and leaves TLS to the browser.

### Build the service libraries

Run `make -j4 service-libs` to build OpenSSL, zlib and libevent together. For a smaller build, name just the targets you need. For example, `make -j4 zlib libevent` leaves OpenSSL alone.

All three use the GNU MIPS compiler and the sources in `services/src/`. The management panel and Tor link the same libevent build. Running `make management` builds libevent if needed and leaves Tor alone.

| Target and rules in `services/` | Headers | Output |
| --- | --- | --- |
| `make openssl` · `openssl.mk` | `build/openssl/include/` | `build/openssl/openssl` plus `libssl.a` and `libcrypto.a` in `build/openssl/lib/` |
| `make zlib` · `zlib.mk` | `build/zlib/include/` | `build/zlib/lib/libz.a` |
| `make libevent` · `libevent.mk` | `build/libevent/include/` | `libevent.a` and `libevent_pthreads.a` in `build/libevent/lib/` |

The bundled OpenSSL 3.5.10 archive omits the `test/` directory. Use the [full release](https://github.com/openssl/openssl/releases/tag/openssl-3.5.10) for OpenSSL's own test suite. The [zlib 1.4](https://github.com/madler/zlib/releases/tag/v1.4) and [libevent 2.1.13](https://github.com/libevent/libevent/releases/tag/release-2.1.13-stable) archives are unmodified upstream releases. See the [zlib notice](LICENSES/zlib/LICENSE) and [libevent license](LICENSES/management/libevent-LICENSE.txt).

### Build curl

Run `make -j4 curl` for the [curl 8.24.0](https://curl.se/download/) command at `build/curl/curl`. This build supports HTTP, HTTPS and explicit proxies, keeps cookies disabled and links OpenSSL and zlib statically. The rules in `services/curl.mk` apply `services/curl-linux.patch` to supply the result of a test that can only run on the target.

The router ships with the [Mozilla roots published by curl on 3 December 2026](https://curl.se/docs/caextract.html). curl and OpenSSL share the bundle in `rootfs/overlay/etc/ssl/certs/ca-certificates.crt`. To refresh it, replace that file with a current, verified bundle and rebuild the ramdisk. The build never downloads certificates or copies trust settings from the host. See the [curl license](LICENSES/curl/COPYING-8.24.0) and [Mozilla Public License](LICENSES/MPL-2.0.txt).

### Build Tor

Run `make -j4 tor` for Tor 0.4.9.18, `tor-resolve` and `tor-gencert` in `build/tor/`. You can build both clients with `make -j4 curl tor`. Make builds the libraries they need and reuses them on later runs. Neither target installs anything on the router or starts a service.

The rules in `services/tor.mk` build from `services/src/tor-0.4.9.18.tar.gz` using the bundled libraries and the cross compiler's atomic runtime. The build skips upstream tests, so configure reports that Python tests are unavailable. You do not need Python to build these programs. The patch `services/tor-mips.patch` handles both 32-bit and 64-bit time values in a log message and initializes the request length in the resolver. See the [Tor notices](LICENSES/tor/Tor-0.4.9.18.txt).

### Install a standalone copy

```sh
make install
cd "$HOME/wndr-2026-run"
./create-disk.sh       # first installation only
./run.sh
```

The 2026 installer uses `~/wndr-2026-run` and leaves the restoration in `~/wndr-run` alone. To install another copy, choose an unused directory with `make install PREFIX="$HOME/another-router"`.

To update, shut down the installed router and repeat the install command from the checkout. The installed disk stays in place. `make clean` removes local build products and leaves settings disks and standalone copies alone.

## Connect LAN clients

The four jacks share one LAN, just like the ports on a switch. Pick any combination of `--lan1` through `--lan4`. Each takes one link. A bridge or an Ethernet switch can put many clients behind one jack. Give each client its own MAC address.

| Example | What plugs into that jack |
| --- | --- |
| `--lan4=host` | This Linux host, using DHCP on LAN4 |
| `--lan1=bridge:br-lab` | All clients on an existing Linux bridge |
| `--lan2=tap:labtap` | A TAP you already own and configured |
| `--lan3=socket:23001` | One local Ethernet peer, such as a second QEMU process |

All four ports accept all four options. For instance, put the host on LAN4, a lab switch on LAN2 and a VM on LAN1.

```sh
./run.sh --lan4=host --lan2=bridge:br-lab --lan1=socket:23001
```

Assigning any port replaces the default wiring. Add `--lan` to put the host on the first free jack, or choose a specific jack with `--lan4=host`, for example. Unassigned ports stay unplugged. Use `./run.sh --help` for the options.

The router serves DHCP on all four LAN ports by default. If you bridge a port to a network with another DHCP server, clients may receive settings from either server. Connecting the same network to two ports can create a switching loop. `--offline` disconnects only the WAN.

<details>
<summary>Connect physical computers or several VMs through one bridge</summary>

If you already have a Linux bridge, use its name directly. The launcher creates a temporary TAP on that bridge and removes the TAP when QEMU exits. It leaves the bridge and its other ports in place. For a TAP you supply yourself, bring it up first. The launcher leaves its settings and ownership alone.

```sh
./run.sh --lan2=bridge:br-lab --offline
```

For a new physical lab, use a spare, unmanaged Ethernet adapter visible to Linux. Connect it directly to another computer or to an isolated switch. The example assumes an unused, down adapter without addresses, routes or a DHCP client. Check its name with `ip -br link`. On WSL, the adapter must appear inside the Linux distribution. Leave the adapter carrying your normal connection alone.

Replace `enp5s0` with that spare adapter. Run these once on the Linux host, stopping if any step fails.

```sh
lab=enp5s0
sudo ip link add br-lab type bridge
sudo ip link set dev "$lab" master br-lab
sudo ip link set dev "$lab" up
sudo ip link set dev br-lab up
./run.sh --lan --lan2=bridge:br-lab --offline
```

Set the computers on the switch to DHCP. They can open the panel themselves. VMs attached to the same bridge can join them. After powering down, undo only the lab setup you created above.

```sh
sudo ip link set dev "$lab" down
sudo ip link set dev "$lab" nomaster
sudo ip link del dev br-lab type bridge
```

</details>

<details>
<summary>Connect two local QEMU clients without setting up a host bridge</summary>

Start the router first. These two loopback ports carry Ethernet frames on a trusted host. The browser still uses the router's LAN address.

```sh
./run.sh --lan1=socket:23001 --lan4=socket:23002 --lan
```

Append the first pair to one client's QEMU command.

```sh
-netdev socket,id=lan,connect=127.0.0.1:23001 \
-device e1000,romfile=,netdev=lan,mac=02:00:00:00:00:02
```

Append the second pair to the other client's command.

```sh
-netdev socket,id=lan,connect=127.0.0.1:23002 \
-device e1000,romfile=,netdev=lan,mac=02:00:00:00:00:03
```

Both clients can use DHCP. In this example the host takes LAN2 and LAN3 is free.

</details>

Check **Attached Devices** in the panel or run `nvram panel clients` on the router. For traffic counters use `nvram panel stats`.

## Source tree

| Directory | Contents | Rebuild |
| --- | --- | --- |
| `kernel/` | Linux for Malta, board configuration and e1000 transmit accounting patch | `make kernel` |
| `system/` | Historical toolchain, uClibc, BusyBox and routing tools | `make system` |
| `services/` | Tor, Privoxy, curl, OpenSSL, Wake-on-LAN and their libraries | `make services` |
| `router/` | Web and console management, NVRAM, DHCP and forwarding | `make router` |
| `rootfs/` | Startup, web panel and filesystem layout | `make ramdisk` |

For a panel change, edit `rootfs/overlay/router/www/`. Add new files to `rootfs/layout` and list their URLs and content types in `router/management/routes.h`. Run `make ramdisk` and restart the guest. See `make help` for smaller targets.

## Licenses

I use the [MIT license](LICENSES/MIT-project.txt) for my original project code and build scripts. Keep the notices in individual files. The [panel artwork notice](LICENSES/panel/artwork.txt) explains which contributions to the two maps and icons are covered. The [2014 thesis and diagram](docs/2014-thesis.md) are historical documents outside that grant.

Third-party components retain their own [licenses and credits](LICENSES/). See the [system and artwork notes](LICENSES/LICENSING-CHANGES.md) and [network service notices](LICENSES/links/SCOPE.md#2026-renovation). The router uses [glibc](LICENSES/toolchain/LGPL-2.1.txt), [uClibc](LICENSES/uclibc/COPYING.LIB) and [GNU Nettle](LICENSES/management/LGPL-3.0.txt) under the applicable GNU Lesser General Public Licenses.

To rebuild a published Debian image, use the source tag for that release. The accompanying glibc source archive includes the cross-build changes for its MIPS libraries. See [how to replace a library or relink the programs](LICENSES/toolchain/STATIC.md#changing-a-library).

This product includes software developed by the University of California, Berkeley and its contributors. This product includes software developed by Craig Metz and Erik Andersen, The Inner Net, and other contributors.
