# Open WNDR in GNS3

What does a server see when a request crosses three home routers? Open **04** to try it. For the two-cable experiment from my 2014 thesis, start with **01**. Only **03** has an external uplink.

| Project | Question | Network |
| --- | --- | --- |
| 01-Figure-7.gns3project | Can TestPC reach DevPC after the router loses power? | Isolated |
| 02-Three-Routers.gns3project | Did the request disappear, or did the reply get lost? | Isolated |
| 03-Internet.gns3project | Can Firefox reach the panel and play a video? Which requests use Tor? | Live WAN via GNS3 NAT |
| 04-Three-OpenWNDRs.gns3project | Which of three routers supplied the source address a host sees? | Isolated |

## Run a project

Use a GNS3 3.1 build with the [MIPS ELF fix](https://github.com/GNS3/gns3-server/pull/3415), [Malta PCI bridge support](https://github.com/GNS3/gns3-server/pull/3413), uBridge and `qemu-system-mipsel` on the same compute. The [GNS3 VM change](https://github.com/GNS3/gns3-vm/pull/219) adds the QEMU package. Check that the actual VM build contains it. Only **03** needs [additional setup](#03--internet-access) for Internet access and Firefox.

1. [Build the projects](#build) or unpack a lab bundle. Keep each `.gns3project` file intact.
2. Choose **Import project**, select one file and keep its MAC addresses. Use the same compute for every node. Each project includes its QEMU images. GNS3 obtains the Docker image for **03** separately. Skip the appliance wizard.
3. Start the nodes. In **03**, start Internet and OpenWNDR first and check the WAN lease before starting TestPC and Firefox. Right-click **TestPC → Web console (Inline)**, press Enter, type `lab` and press Enter again. If DHCP is still starting, wait a little and repeat.
4. The router console accepts `nvram panel status`. TestPC is where the `lab` command lives.
5. For shutdown, type `poweroff` on each Open WNDR, wait for the routers to stop, then stop the other nodes. Use separate projects for different experiments.

Use a private compute. Anyone with console access can administer the guests. Keep the LANs private because the panel uses HTTP and the factory login is shared. Tor starts off on fresh disks. Each router expects five fixed MACs in a specific order. Keep the supplied cabling so identical LAN MACs stay on separate Ethernet segments.

Each auxiliary MIPS guest configures its own Malta interrupt controller before bringing up Ethernet. In TestPC, run `cat /tmp/irq.log` to check for `level verified`. Both TestPC ports can share IRQ 11. The helper uses the IRQs the kernel reports for the emulated e1000 cards and preserves the other bits. If the board, MACs or interrupt setup fail the check, the guest leaves Ethernet down. Stop that guest in GNS3 and reimport with the supplied MACs.

## 04 · Three Open WNDRs

TestPC gets a lease from R1. The WAN of R1 plugs into LAN1 of R2, whose WAN plugs into LAN1 of R3. DevPC and MidPC are plugged into LAN2 of R2 and R3 respectively. Origin sits on R3's WAN and has no default route. There is no Internet connection. The three routers use identical kernel and router images and independent writable disks. Allow 1,152 MiB of guest RAM plus overhead.

On TestPC run `lab`. Each HTTP server reports its peer address. Separate ping replies start at TTL 64. Predict the three source addresses and reply TTLs before you read the results.

| Server | Destination | Source seen by the server | Reply TTL at TestPC |
| --- | --- | --- | --- |
| DevPC | 10.12.0.20 | 10.12.0.15 on R1 | 63 |
| MidPC | 10.23.0.20 | 10.23.0.15 on R2 | 62 |
| Origin | 10.30.0.10 | 10.30.0.15 on R3 | 61 |

Try removing a route in the running guest. **Enter the route commands only on the indicated emulated router.** Run `lab` on TestPC after every change.

| Router | Command | Expected result |
| --- | --- | --- |
| R2 | `route del default` | DevPC and MidPC answer. Origin fails. |
| R2 | `route add default gw 10.23.0.1 dev eth1` | All three answer. |
| R1 | `route del default` | DevPC answers. The test stops at MidPC. |
| R1 | `route add default gw 10.12.0.1 dev eth1` | All three answer again. |

R2 can reach MidPC directly on its WAN subnet. It needs the default route for Origin. The commands change the active table only. A reboot or lease renewal can restore a default route. Inspect it with `route -n`.

Try `cat /proc/cpuinfo`, `cat /proc/interrupts` and `cat /sys/class/net/eth0/device/uevent` in a router console to see what Linux detects.

## 01 · Figure 7

This reproduces the wired network arrangement on pp. 56–57 of the [thesis](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2026-RENOVATION/blob/main/docs/PRACAVF.pdf). It uses the 2026 wired port of the software. The original board, vendor firmware and radios are outside the emulation.

1. On TestPC, `lab` should show DevPC seeing 172.20.8.15, the router WAN address.
2. Run `lab arm 30` on TestPC and `poweroff` on OpenWNDR. Wait for the timer.
3. On TestPC run `lab rescue`. DevPC should see 172.20.8.30 from the spare cable. Ordinary tests stop while this cable is up.
4. Restart OpenWNDR, run `lab arm 600` on TestPC and retry `lab`.

## 02 · Two static routes

OpenWNDR provides NAT. R2 and R3 are small Linux routers. DevPC and Origin both see 172.20.8.15, although their reply TTLs are 63 and 61. Compare that with 04.

- On R2 run `transit down`. TestPC's `lab` still reaches DevPC. R2 has lost the forward route to 10.30.0.0/24. Run `transit up` and verify on TestPC.
- On R3 repeat the exercise. R3 has lost the return route to 172.20.8.0/24. Capture the Origin link to distinguish the two failures. Only in this case should you see the SYN arrive and a SYN-ACK leave.
- Restore R3 with `transit up`. If the ten-minute recovery timer has expired, use `lab arm 600` on TestPC.

## 03 · Internet access

This project can contact external services as soon as the router or the browser starts. Keep the LAN private and use a test session without personal accounts. Webterm can retain its Firefox profile between runs.

### Before importing

On the **GNS3 compute** check the [NAT network](https://docs.gns3.com/docs/using-gns3/advanced/the-nat-node), Docker support and TigerVNC server (`Xtigervnc` or `Xvnc`). A missing `virbr0` usually means the compute's libvirt NAT network needs attention. Choose an upstream subnet outside 192.168.1.0/24.

The Firefox node uses the GNS3 [Webterm appliance](https://github.com/GNS3/gns3-registry/blob/master/appliances/webterm.gns3a). The project carries its DHCP configuration. The Docker image lives on the compute. Make `gns3/webterm:latest` available there through GNS3's Docker manager or run `docker pull gns3/webterm:latest` on that compute. The tag can change. Record the image ID when comparing runs. The other three projects need neither Docker nor a NAT network.

### Open the panel and try a video

1. Start **Internet** and **OpenWNDR**. On the OpenWNDR console, run `nvram panel status` and wait for a WAN lease, gateway and DNS.
2. Start **TestPC** on LAN1 and **Firefox** on LAN2. They are separate DHCP clients. On TestPC, `lab` checks the panel and `lab status` shows the lease, route, DNS and clock. This lab has no recovery cable.
3. Right-click **Firefox → Web console (Inline)** to open the VNC desktop. Inside that desktop, visit `http://192.168.1.1/`. The factory login is `admin` with password `password`. Use the browser in the node so the request goes to the lab router. Your host keeps its own routes and browser settings.
4. With the browser proxy off, open `https://www.youtube.com/` and try a video. On TestPC, `lab youtube` checks only the HTTPS response. Video codecs, playback performance and audio depend on the browser and remote desktop. To see the path, capture the LAN2 and WAN links in GNS3 while loading a new page.

The panel may report **Internet unverified** if its IPv4 probe gets no reply even while HTTPS works. If TestPC works but Firefox has no address, check **Firefox → Edit config** for `auto eth0` and `iface eth0 inet dhcp` on separate lines. Restart the Firefox node after the router is ready.

### Compare direct and proxied requests

1. On OpenWNDR run `nvram panel tor on`. Repeat `nvram panel tor` until you see `PROGRESS=100` and `circuit-established=1`. The initial OK means startup was requested. Turning on Tor leaves ordinary browsing direct.
2. On TestPC run `lab live`. Type `LIVE` only if you accept sending one direct and one proxied HTTPS request to check.torproject.org. The direct request discloses your usual public IP to that service. Expect `IsTor=false` for direct and `IsTor=true` through Privoxy. This result applies only to those requests.
3. To try the proxy in the lab browser, set its HTTP proxy to `192.168.1.1`, port `9049`, use it for HTTPS too, and exclude `192.168.1.1` so the panel stays reachable. Open `https://check.torproject.org/` there for a separate check. This setup offers no anonymity guarantee.
4. Clear any browser proxy you set. Stop Firefox and TestPC, then run `nvram panel tor off` and `poweroff` on OpenWNDR. Stop Internet last.

## Build

Use x86-64 Linux, a case-sensitive path without spaces and Python 3.10 or later. Install the [router build dependencies](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2026-RENOVATION#build-from-source) and the lab tools. On Debian 13 these additional packages provide the emulator, disk utilities, renderer and fonts.

```sh
sudo apt install python3 qemu-system-mips qemu-utils e2fsprogs util-linux inkscape fonts-dejavu-core
```

### From this checkout

From the repository root, choose a new output directory. Once the dependencies are installed, these commands run offline. No Open WNDR release download, GNS3 server or Docker daemon is needed to build the projects.

```sh
make -j4
cd labs/gns3
python3 build-labs.py --from-build out
```

The builder reads `build/vmlinux` and `build/router.cpio`. It runs a copy of `create-disk.sh` in a new directory and converts the fresh disk to QCOW2. Your existing `local/state.ext4` stays private. Local image names include a content hash so different builds can coexist in GNS3.

### From the v1.0.0 kit

To use the published router images, download [OpenWNDR-2026-GNS3.zip](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2026-RENOVATION/releases/tag/v1.0.0) and start from the repository root. The builder checks the kit's SHA-256 before reading the images and notices.

```sh
make -j4 system
cd labs/gns3
python3 build-labs.py "$HOME/Downloads/OpenWNDR-2026-GNS3.zip" out
```

Both methods compile the HTTP responder and PCI interrupt helper. The kit route only needs `make system` for the MIPS toolchain and runtime. If you have a complete compatible little-endian MIPS uClibc SDK, you can skip that step and set `WNDR_CC` to its compiler and `WNDR_LDFLAGS` to any extra linker flags.

### Check the result

The builder boots two isolated QEMU guests to save R2 and R3 settings for project 04. Filesystem timestamps and identifiers can differ between builds. Before publishing the output it checks the topology, QEMU image checksums, settings disks, guest programs and Firefox network settings. From `labs/gns3` you can repeat the checks and run the host tests.

```sh
python3 -m unittest discover -s source
python3 -m source.verify out
(cd out && sha256sum -c SHA256SUMS)
```

Keep the projects, sources, notices and checksums together when distributing a build. Provide the corresponding router and component sources from the checkout you built, or the [v1.0.0 source](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2026-RENOVATION/tree/v1.0.0) for the kit. The Webterm image stays separate.

### Check interrupt handling

The host test uses a C compiler and a directory of regular files to model the registers and device files. It checks shared IRQ 11, IRQ 10 by itself, the two-line bridge, preservation of existing bits and rejection of unexpected hardware.

For a functional check in 03, first run `lab` on TestPC. Use `cat /tmp/irq.log` to confirm readback and `cat /proc/interrupts` to see which lines the interfaces share. Run concurrent transfers through the guest to a controlled server on the WAN side, then repeat both the interrupt count and the panel check. The NIC interrupt count should increase and the panel should still answer. Pinging TestPC's own lease will stay local. For a LAN probe use `ping -c 2 192.168.1.1`.
