# Restoring my 2014 WNDR4500v2 Tor router in QEMU

In 2014 I was building custom firmware for my NETGEAR WNDR4500v2. I wanted to use Tor in one browser while everyone else on the LAN carried on as usual. The switch on the router's home page started Tor and Polipo together. I could point a browser at Polipo's HTTP proxy to send its traffic through Tor. Everything else kept using the normal Internet connection.

Twelve years later, you can boot the wired router on QEMU's MIPS Malta board. Connect a laptop or a virtual machine, give it a DHCP reservation in the web panel and watch its traffic at the serial console. Power the router off and the reservation will still be there tomorrow.

[Run the router](#run-the-router) · [Build from source](#build-from-source) · [Connect LAN clients](#connect-lan-clients) · [Explore the source](#source-tree)

<img src="docs/router-status.png" width="720" alt="The Advanced tab shows the LAN address, the WAN lease and both wireless radios switched off.">

*Router Status in Firefox. The guest serves the panel at 192.168.1.1 and has a WAN lease of 172.20.8.15.*

## What's original?

This project brings back my March 2014 build based on NETGEAR firmware **V1.0.0.42_1.0.25**. The five C programs I wrote in 2013 and 2014 to start, stop and monitor Tor are in `services/helpers/`. I kept the comments, including this warning about mixing versions.

> Sorry, but to go forward you must leave the past behind
>
> — `V2tor-monitor.c`, 16 March 2014

The old kernel expected a Broadcom board. Linux 6.1.195 now drives five emulated Ethernet adapters. Four form the LAN bridge and one handles the WAN. Linux routes the packets and performs NAT. There are no emulated radios.

Where I couldn't confirm permission to redistribute a vendor component, I used an open-source alternative. In place of the original `httpd`, Boa now serves the web pages and `lan-admin` handles sign-in.

I kept the familiar Basic and Advanced tabs and rewrote much of the web interface, including the live status displays and settings forms. New management code handles DHCP, port forwarding, static routes and backups.

The Tor switch is still on the home page, right where I put it in 2014. For [licensing reasons](LICENSES/LICENSING-CHANGES.md#panel), I replaced the original banner and several dashboard icons. I drew the MMXIV lettering on the new map, and three linked routers now stand in for the Tor logo.

**For private labs only. Never flash these images to hardware.** The dashboard shows whether Tor 0.2.4.21 and Polipo are running locally. It cannot confirm a working Tor circuit. Don't rely on this historical software for anonymity.

## Run the router

On Debian or Ubuntu, install the runtime tools once.

```sh
sudo apt install qemu-system-mips e2fsprogs util-linux iproute2
```

- **Prebuilt runtime** — download `wndr-2014-runtime.tar.gz` from [v1.0.0](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2014-RESTORATION/releases/tag/v1.0.0). Extract it into a fresh directory and enter `wndr-2014/`. The 32 MiB settings disk is included.
- **Source checkout** — [build the images](#build-from-source) and stay in the repository root. Run `./create-disk.sh` once if you don't already have `local/state.ext4`.

Start the router as a regular user. The launcher uses `sudo` to connect your Linux host to LAN1.

```sh
./run.sh
```

Leave the terminal open. Once the router starts, visit <http://192.168.1.1/> on the same Linux host. On WSL 2, use Linux Firefox in the same distribution.

The terminal is the router's serial console. Press **Ctrl+C** to interrupt a command such as `ping`. To shut down, type `poweroff` at the guest prompt and wait for QEMU to exit.

Sign in with `admin` and `password`. Change the password under **Advanced → Administration → Set Password**.

### Try it from both sides

1. In **Advanced → Setup → LAN Setup**, change only **Device Name** to `LabRouter`. Click **Apply** and confirm.
2. At the router's `#` prompt, type `nvram panel lan`. The first line should now begin with `LabRouter`. Try `nvram panel stats` for traffic counters or `nvram panel help` for more commands.
3. Type `poweroff` in the guest and wait for QEMU to exit. Run `./run.sh` again and check the name in Firefox.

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

If the shell cannot find `mkfs.ext4` or `debugfs` after installing `e2fsprogs`, include the system tools with `export PATH="$PATH:/usr/sbin:/sbin"`.

The default connection needs a writable `/dev/net/tun`. It uses a temporary TAP (`wndr0`) at `192.168.1.250/24`. The host can reach the router and the other clients on `192.168.1.0/24`. Its default route and DNS stay unchanged. Keep `.250` free. For a larger lab you can end the DHCP pool at `.249` in LAN Setup. Exclude the router address from any browser proxy.

If the guest shell works but the panel does not open, run `ip route get 192.168.1.1` in a second terminal on the Linux host. With factory settings, look for `dev wndr0` and `src 192.168.1.250`. A successful ping from the guest to the Internet only tests the WAN.

If the Linux routing table already covers that subnet, the automatic host connection stops. Check for overlap with your home network or VPN, including networks on the Windows side of WSL. Leave existing routes alone. Use `./run.sh --console` for the serial console alone or [connect an isolated lab](#connect-lan-clients) through an existing bridge. For a custom subnet, configure your own TAP and host address, then use `./run.sh --lan1=tap:mytap`. See `nvram panel help` for `lan set`.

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

On Debian 13 or Ubuntu 22.04, install the following packages and run Make from the repository root. Ubuntu supplies the MIPS packages in Universe.

```sh
sudo apt install build-essential binutils gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu \
  libc6-dev-mipsel-cross flex bison bc m4 perl patch tar gzip xz-utils bzip2 \
  libelf-dev libssl-dev zlib1g-dev
make -j4
```

Once those packages are installed, the build runs offline. The system MIPS compiler builds Linux and the router programs. For uClibc, BusyBox 1.7.2 and the historical services, Make builds the older cross compiler from the included binutils 2.17 and GCC 4.2.3 sources. No vendor SDK or firmware download is required.

[Run the router](#run-the-router) from the checkout. The launcher finds `build/vmlinux` and `build/router.cpio` there.

<details>
<summary>Install or update a standalone copy</summary>

```sh
make install
cd "$HOME/wndr-run"
```

To choose a different location outside the checkout, use `make install PREFIX="$HOME/another-router"`. Each copy has its own `local/` directory. Create a disk there or copy one from a stopped router.

To update, shut down the installed router and repeat the install command from the checkout. The installed disk stays in place. `make clean` removes local build products and leaves settings disks and standalone copies alone.

</details>

## Connect LAN clients

The four jacks share one LAN, just like the ports on a switch. Pick any combination of `--lan1` through `--lan4`. Each takes one link. A bridge or an Ethernet switch can put many clients behind one jack. Give each client its own MAC address.

| Example | What plugs into that jack |
| --- | --- |
| `--lan4=host` | This Linux host, with access to the whole factory LAN |
| `--lan1=bridge:br-lab` | All clients on an existing, isolated Linux bridge |
| `--lan2=tap:labtap` | A TAP you already own and configured |
| `--lan3=socket:23001` | One local Ethernet peer, such as a second QEMU process |

All four ports accept all four options. For instance, put the host on LAN4, a lab switch on LAN2 and a VM on LAN1.

```sh
./run.sh --lan4=host --lan2=bridge:br-lab --lan1=socket:23001
```

Assigning any port replaces the default wiring. Add `--lan` to put the host on the first free jack, or choose a specific jack with `--lan4=host`, for example. Unassigned ports stay unplugged. Use `./run.sh --help` for the options.

**Keep the lab separate.** The router serves DHCP on every LAN jack. Never bridge it to a home or office network. Connect each external network only once to avoid a switching loop. `--offline` disconnects the WAN only.

<details>
<summary>Connect physical computers or several VMs through one bridge</summary>

If your lab already has an isolated Linux bridge, use its name directly. The launcher creates a temporary TAP on that bridge and removes the TAP when QEMU exits. It leaves the bridge and its other ports in place. For a TAP you supply yourself, bring it up first. The launcher leaves its settings and ownership alone.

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
| `services/` | Tor, Polipo, the original helpers and their libraries | `make services` |
| `router/` | Web and console management, NVRAM, DHCP and forwarding | `make router` |
| `rootfs/` | Startup, web panel and filesystem layout | `make ramdisk` |

For a panel change, edit `rootfs/overlay/router/www/`. List any new files in `rootfs/layout`, then run `make ramdisk`. See `make help` for smaller targets.

## Licenses

See the MIT notices for my [original helpers](LICENSES/helpers/MIT.txt) and [restoration work](LICENSES/MIT-project.txt). Third-party components retain their own [licenses and credits](LICENSES/). The [redistribution notes](LICENSES/LICENSING-CHANGES.md) explain the replacement artwork and omitted country tables. [Relinking instructions](LICENSES/toolchain/STATIC.md#changing-a-library) cover the statically linked programs.

If you downloaded the runtime, follow the source links in the [online copy of the v1.0.0 notes](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2014-RESTORATION/blob/v1.0.0/LICENSES/LICENSING-CHANGES.md). The [release](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2014-RESTORATION/releases/tag/v1.0.0) includes the Debian glibc sources and cross-build changes in `wndr-2014-glibc-source.tar.gz`.
