# Open WNDR in GNS3

What does a server see when a request crosses three home routers? Open **04** to try it. For the two-cable experiment from my 2014 thesis, start with **01**. Only **03** has an external uplink.

| Project | Question | Network |
| --- | --- | --- |
| 01-Figure-7.gns3project | Can TestPC reach DevPC after the router loses power? | Isolated |
| 02-Three-Routers.gns3project | Did the request disappear, or did the reply get lost? | Isolated |
| 03-Internet.gns3project | Can a client reach a public HTTPS site? Can the router establish a Tor circuit? | Live WAN via GNS3 NAT |
| 04-Three-OpenWNDRs.gns3project | Which of three routers supplied the source address a host sees? | Isolated |

## Run a project

Use a GNS3 3.1 build with the [MIPS ELF fix](https://github.com/GNS3/gns3-server/pull/3415), [Malta PCI bridge support](https://github.com/GNS3/gns3-server/pull/3413), uBridge and `qemu-system-mipsel` on the same compute. The [GNS3 VM change](https://github.com/GNS3/gns3-vm/pull/219) adds the QEMU package. Check that the actual VM build contains it. For 03, also check that the [GNS3 NAT node](https://docs.gns3.com/docs/using-gns3/advanced/the-nat-node) works.

1. [Build the projects](#build) or unpack a lab bundle. Keep each `.gns3project` file intact.
2. Choose **Import project**, select one file and keep its MAC addresses. Use the same compute for every node. The project includes the kernel, disks and initial RAM filesystems. Skip the appliance wizard.
3. Start the nodes. In **03**, start Internet and OpenWNDR first and check the WAN lease before starting TestPC. Right-click **TestPC → Web console (Inline)**, press Enter, type `lab` and press Enter again. If DHCP is still starting, wait a little and repeat.
4. The router console accepts `nvram panel status`. TestPC is where the `lab` command lives.
5. For shutdown, type `poweroff` on each Open WNDR, wait for the routers to stop, then stop the other nodes. Use separate projects for different experiments.

Use a private compute. Anyone with console access can administer the guests. Keep the LANs private because the panel uses HTTP and the factory login is shared. Tor starts off on fresh disks. Each router expects five fixed MACs in a specific order. Keep the supplied cabling so identical LAN MACs stay on separate Ethernet segments.

Each auxiliary guest configures its own Malta interrupt controller before bringing up Ethernet. In TestPC, run `cat /tmp/irq.log` to check for `level verified`. Both TestPC ports can share IRQ 11. The helper uses the IRQs the kernel reports for the emulated e1000 cards and preserves the other bits. If the board, MACs or interrupt setup fail the check, the guest leaves Ethernet down. Stop that guest in GNS3 and reimport with the supplied MACs.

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

Starting this project can send traffic outside the lab. The router may probe connectivity through its WAN as soon as it starts. This lab has no recovery cable. The NAT node uses the GNS3 compute's NAT interface, typically `virbr0` on Linux. If GNS3 reports that it is missing, check the compute's libvirt NAT network before starting this project. Avoid an upstream subnet overlapping 192.168.1.0/24. Leave the other projects isolated.

| Console | Action |
| --- | --- |
| OpenWNDR | Run `nvram panel status` and check for a WAN lease, gateway and DNS. Then start TestPC so it picks up the current DNS settings over DHCP. |
| TestPC | Run `lab` to check the local panel. Use `lab status` to inspect the DHCP settings, DNS and UTC clock. |
| TestPC | Run `lab youtube` to request the YouTube home page over direct HTTPS. A page response tests reachability. Playback needs a graphical browser on the lab LAN. |
| OpenWNDR | Optionally run `nvram panel tor on`, then repeat `nvram panel tor` until you see `PROGRESS=100` and `circuit-established=1`. An initial OK only means startup was requested. |
| TestPC | Optionally run `lab live`. Type `LIVE` only if you accept sending a direct and a proxied HTTPS request to check.torproject.org. The direct request discloses your usual IP to that service. Expect false then true for IsTor when only the proxied request uses Tor. |
| OpenWNDR | Finish with `nvram panel tor off`, then `poweroff`. |

The panel can show **Internet unverified** when its IPv4 probe gets no reply. HTTPS can still work. Check the two paths separately. Only the proxied request in `lab live` selects Privoxy at `192.168.1.1:9049`. The result applies to those two requests and gives no anonymity guarantee.

## Build

On x86-64 Linux, install the [build dependencies](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2026-RENOVATION#build-from-source) and run `make system` from the repository root. This builds the MIPS toolchain, headers and runtime used by the lab guests. If you already have a compatible little-endian MIPS uClibc SDK with startup files and libraries, set `WNDR_CC` to its compiler and use `WNDR_LDFLAGS` for any extra linker flags.

Install Python 3.10 or newer, QEMU with `qemu-system-mipsel` and `qemu-img`, Inkscape and DejaVu Sans. Download the [v1.0.0 release](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2026-RENOVATION/releases/tag/v1.0.0) asset named `OpenWNDR-2026-GNS3.zip`. In the directory containing this guide, choose a new output directory.

```sh
python3 source/test_peer_irqs.py
python3 build-labs.py "$HOME/Downloads/OpenWNDR-2026-GNS3.zip" out
(cd out && sha256sum -c SHA256SUMS)
```

The builder checks the release archive's SHA-256 and compiles the HTTP responder and PCI interrupt helper. It starts two isolated QEMU guests to save the settings for R2 and R3 in project 04 through the router console. Filesystem timestamps can differ between builds.

The build checks each archive's links, image checksums, settings disks and guest programs. Repeat these checks with `python3 -m source.verify out`. For distribution, include the whole output directory with the sources and component notices. The [router source](https://github.com/Marcin-kowalczyk-polenergia/QEMU-OPEN-WNDR-2026-RENOVATION/tree/v1.0.0) and component source archives are available at the same release.

### Check interrupt handling

The host test uses a C compiler and a directory of regular files to model the registers and device files. It checks shared IRQ 11, IRQ 10 by itself, the two-line bridge, preservation of existing bits and rejection of unexpected hardware.

For a functional check in 03, first run `lab` on TestPC. Use `cat /tmp/irq.log` to confirm readback and `cat /proc/interrupts` to see which lines the interfaces share. Run concurrent transfers through the guest to a controlled server on the WAN side, then repeat both the interrupt count and the panel check. The NIC interrupt count should increase and the panel should still answer. Pinging TestPC's own lease will stay local. For a LAN probe use `ping -c 2 192.168.1.1`.
