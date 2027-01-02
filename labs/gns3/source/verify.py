"""Check the actual project archives before distribution or after a download."""

import argparse
import hashlib
import json
import zipfile
from pathlib import Path

from .images import entries
from .topology import DHCP, PROJECTS, WEBTERM, interfaces


def check_project(path, lab, counts):
    with zipfile.ZipFile(path) as archive:
        topo = json.loads(archive.read("project.gns3"))["topology"]
        nodes = {node["node_id"]: node for node in topo["nodes"]}
        if (
            len(nodes) != len(topo["nodes"])
            or len({n["name"] for n in nodes.values()}) != len(nodes)
            or (len(nodes), len(topo["links"])) != counts
        ):
            raise ValueError(f"{path.name} has an unexpected topology")
        online = lab == "03"
        external = {
            n["name"]: n["node_type"]
            for n in nodes.values()
            if n["node_type"] != "qemu"
        }
        expected = {"Internet": "nat", "Firefox": "docker"} if online else {}
        if external != expected:
            raise ValueError(f"{path.name} has an unexpected network device")
        extra_files = []
        ports = {}
        for link in topo["links"]:
            if link["link_type"] != "ethernet" or any(
                p["port_number"] != 0 for p in link["nodes"]
            ):
                raise ValueError(f"{path.name} has an unexpected link")
            a, b = [
                (nodes[p["node_id"]]["name"], p["adapter_number"])
                for p in link["nodes"]
            ]
            if a == b or a in ports or b in ports:
                raise ValueError(f"{path.name} reuses a port")
            ports[a], ports[b] = b, a
        if online:
            if ports.get(("Internet", 0)) != ("OpenWNDR", 1):
                raise ValueError("GNS3 NAT must connect to the router WAN")
            browser = next(n for n in nodes.values() if n["name"] == "Firefox")
            if (
                browser["properties"] != {"image": WEBTERM, "adapters": 1}
                or browser["console_type"] != "vnc"
                or ports.get(("Firefox", 0)) != ("OpenWNDR", 2)
            ):
                raise ValueError("Firefox must use Webterm, VNC and router LAN2")
            config = interfaces(browser["node_id"])
            if config not in archive.namelist() or archive.read(config) != DHCP:
                raise ValueError("Firefox needs automatic DHCP on eth0")
            extra_files.append(config)
        recovery = ("Bench", 3) if lab in ("01", "02") else None
        gateway = "R1" if lab == "04" else "OpenWNDR"
        if ports.get(("TestPC", 0)) != recovery or ports.get(("TestPC", 1)) != (
            gateway,
            0,
        ):
            raise ValueError(f"{path.name} has incorrect TestPC cabling")

        routers = [
            n["properties"]
            for n in nodes.values()
            if n["properties"].get("hda_disk_image")
        ]
        expected = 3 if lab == "04" else 1
        if (
            len(routers) != expected
            or len({r["hda_disk_image"] for r in routers}) != expected
            or len({(r["kernel_image"], r["initrd"]) for r in routers}) != 1
        ):
            raise ValueError(
                f"{path.name} needs separate settings disks and one router image"
            )

        layout = json.loads(Path(__file__).with_name("layout.json").read_text())
        digests = {}
        for node in nodes.values():
            if node["node_type"] != "qemu":
                continue
            props = node["properties"]
            if props["options"] != layout["router"]["options"]:
                raise ValueError(f"{path.name} has unexpected QEMU options")
            keys = ["kernel_image", "initrd"]
            if "hda_disk_image" in props:
                keys.append("hda_disk_image")
            for key in keys:
                name = "images/QEMU/" + props[key]
                if name not in digests:
                    digests[name] = hashlib.md5(
                        archive.read(name), usedforsecurity=False
                    ).hexdigest()
                if digests[name] != props[key + "_md5sum"]:
                    raise ValueError(f"{path.name} has a mismatched {key}")
        if sorted(archive.namelist()) != sorted(
            ["project.gns3", *digests, *extra_files]
        ):
            raise ValueError(f"{path.name} contains unexpected files")
        test = next(n for n in nodes.values() if n["name"] == "TestPC")
        initrd = archive.read("images/QEMU/" + test["properties"]["initrd"])
        guest = {
            k: data
            for k, _, data in entries(initrd)
            if k in {"bin/lab", "bin/peer-irqs", "bin/transit"}
        }
        if (
            "bin/peer-irqs" not in guest
            or ("bin/transit" in guest) != (lab == "02")
            or (b"check.torproject.org" in guest["bin/lab"]) != online
        ):
            raise ValueError(f"{path.name} has the wrong guest programs")


def check(folder):
    for name, counts in zip(PROJECTS, [(5, 5), (7, 7), (4, 3), (7, 6)]):
        check_project(folder / (name + ".gns3project"), name[:2], counts)
        print("Checked", name, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    check(parser.parse_args().folder)
