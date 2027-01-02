"""Portable GNS3 projects. All links are native GNS3 Ethernet links."""

import base64
import hashlib
import json
import uuid
import zipfile
from pathlib import Path

from . import diagram
from .images import register
from .provision import settings

PROJECTS = ("01-Figure-7", "02-Three-Routers", "03-Internet", "04-Three-OpenWNDRs")
WEBTERM = "gns3/webterm:latest"
DHCP = b"auto eth0\niface eth0 inet dhcp\n"


def interfaces(node_id):
    return f"project-files/docker/{node_id}/etc/network/interfaces"


def background(lab):
    if lab in ("01", "02"):
        return diagram.artwork(lab == "02")
    name = "online.svg" if lab == "03" else "cascade.svg"
    return Path(__file__).with_name(name).read_text()


def drawing(png, uid, width, height):
    # GNS3 Web UI displays one SVG shape per drawing. Use one image below
    # the interactive devices so labels remain aligned with their ports.
    data = base64.b64encode(png).decode("ascii")
    svg = (
        '<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
        f'width="{width}" height="{height}"><image width="{width}" height="{height}" '
        f'xlink:href="data:image/png;base64,{data}"/></svg>'
    )
    return {
        "drawing_id": uid("background"),
        "x": -width // 2,
        "y": -height // 2,
        "z": -5,
        "locked": True,
        "rotation": 0,
        "svg": svg,
    }


def project(name, template, media, peers, png):
    lab = name[:2]
    width, height = {"03": (1020, 552), "04": (1120, 500)}.get(
        lab, (diagram.WIDTH, diagram.HEIGHT)
    )
    namespace = uuid.uuid5(uuid.NAMESPACE_URL, f"urn:openwndr:gns3:{name}")

    def uid(label):
        return str(uuid.uuid5(namespace, label))

    nodes, links = [], []
    spec, boot = template["router"], template["images"]
    images = media.copy()

    peer_init = register(images, "wndr-peers", peers, "cpio.gz")
    positions = diagram.geometry(lab == "02")
    if lab == "03":
        positions = {
            "TestPC": (146, 166),
            "Firefox": (146, 318),
            "OpenWNDR": (510, 242),
            "Internet": (774, 242),
        }
    elif lab == "04":
        positions = {
            "TestPC": (94, 198),
            "R1": (322, 198),
            "R2": (552, 198),
            "R3": (782, 198),
            "Origin": (1012, 198),
            "DevPC": (552, 377),
            "MidPC": (782, 377),
        }

    def add(label, role, count, symbol):
        x, y = positions[label]
        w, h = diagram.SIZES[symbol]
        props = {"qemu_path": "qemu-system-mipsel"}
        if role == "router":
            props.update({k: v for k, v in spec.items() if k != "console_type"})
            props.update(boot)
            if lab == "04" and label in ("R2", "R3"):
                disk = settings(
                    spec,
                    media[boot["kernel_image"]],
                    media[boot["initrd"]],
                    media[boot["hda_disk_image"]],
                    int(label[1]),
                )
                props["hda_disk_image"] = register(
                    images, "wndr-" + label.lower(), disk, "qcow2"
                )
        else:
            props.update(
                {k: spec[k] for k in ("platform", "options", "cpus", "adapter_type")}
            )
            props.update(
                adapters=count,
                ram=96,
                kernel_image=boot["kernel_image"],
                initrd=peer_init,
                linked_clone=False,
                port_name_format="eth{adapter}",
                kernel_command_line=spec["kernel_command_line"]
                + f" quiet lab_id={lab} lab_role={role}",
            )
            prefix = "02:46:07:04" if lab == "04" else "02:46:07:14"
            props["custom_adapters"] = [
                {
                    "adapter_number": i,
                    "port_name": f"eth{i}",
                    "mac_address": f"{prefix}:{len(nodes) + 1:02x}:{i:02x}",
                    "adapter_type": "e1000",
                }
                for i in range(count)
            ]
        for key in boot:
            if key in props:
                # The GNS3 project schema uses MD5 for matching imported images.
                props[key + "_md5sum"] = hashlib.md5(
                    images[props[key]], usedforsecurity=False
                ).hexdigest()
        display = {
            k: props.pop(k)
            for k in ("port_name_format", "first_port_name")
            if k in props
        }
        below = lab in ("01", "02") and label in ("TestPC", "DevPC")
        nodes.append(
            dict(
                **display,
                custom_adapters=props["custom_adapters"],
                name=label,
                node_id=uid(label),
                compute_id="local",
                node_type="qemu",
                x=x - width // 2 - w // 2,
                y=y - height // 2 - h // 2,
                z=1,
                console_type=spec["console_type"],
                console_auto_start=False,
                properties=props,
                symbol=f":/symbols/{symbol}.svg",
                label={
                    "text": label,
                    "x": 8 if below else None,
                    "y": h + 2 if below else -30,
                    "rotation": 0,
                    "style": "font-family: Sans Serif;font-size: 11pt;font-weight: bold;fill: #204358;fill-opacity: 1.0;",
                },
            )
        )

    def router(label):
        add(label, "router", spec["adapters"], "router")

    def connect(a, i, b, j, color, kind=1):
        links.append(
            {
                "link_id": uid(f"{a}/{i}-{b}/{j}"),
                "link_type": "ethernet",
                "suspend": False,
                "filters": {},
                "link_style": {"type": kind, "width": 3, "color": color},
                "nodes": [
                    {"node_id": uid(k), "adapter_number": n, "port_number": 0}
                    for k, n in ((a, i), (b, j))
                ],
            }
        )

    if lab in ("01", "02"):
        if lab == "02":
            add("R2", "r2", 2, "router")
            add("R3", "r3", 2, "router")
            add("Origin", "origin", 1, "server")
            connect("R2", 0, "Bench", 0, diagram.BLUE)
            connect("R2", 1, "R3", 0, diagram.PLUM)
            connect("R3", 1, "Origin", 0, diagram.PLUM)
        else:
            add("Campus", "campus", 1, "server")
            connect("Campus", 0, "Bench", 0, diagram.BLUE)
        add("Bench", "switch", 4, "ethernet_switch")
        add("DevPC", "dev", 1, "computer")
        router("OpenWNDR")
        add("TestPC", "test", 2, "computer")
        connect("Bench", 1, "DevPC", 0, diagram.BLUE)
        connect("Bench", 2, "OpenWNDR", 1, diagram.BLUE)
        connect("OpenWNDR", 0, "TestPC", 1, diagram.SEA)
        connect("Bench", 3, "TestPC", 0, diagram.AMBER, 2)
    elif lab == "03":
        add("TestPC", "test", 2, "computer")
        router("OpenWNDR")
        x, y = positions["Firefox"]
        nodes.append(
            {
                "name": "Firefox",
                "node_id": uid("Firefox"),
                "node_type": "docker",
                "compute_id": "local",
                "properties": {"image": WEBTERM, "adapters": 1},
                "symbol": "firefox.svg",
                "x": x - width // 2 - 34,
                "y": y - height // 2 - 35,
                "z": 1,
                "console_type": "vnc",
                "console_auto_start": False,
            }
        )
        x, y = positions["Internet"]
        nodes.append(
            {
                "name": "Internet",
                "node_id": uid("Internet"),
                "node_type": "nat",
                "compute_id": "local",
                "properties": {},
                "symbol": ":/symbols/nat.svg",
                "x": x - width // 2,
                "y": y - height // 2 - 30,
                "z": 1,
                "console_type": "none",
            }
        )
        connect("TestPC", 1, "OpenWNDR", 0, diagram.SEA)
        connect("Firefox", 0, "OpenWNDR", 2, diagram.PLUM)
        connect("OpenWNDR", 1, "Internet", 0, diagram.AMBER)
    elif lab == "04":
        add("TestPC", "test", 2, "computer")
        for label in ("R1", "R2", "R3"):
            router(label)
        add("Origin", "origin", 1, "server")
        add("DevPC", "dev", 1, "computer")
        add("MidPC", "mid", 1, "computer")
        connect("TestPC", 1, "R1", 0, diagram.SEA)
        connect("R1", 1, "R2", 0, diagram.BLUE)
        connect("R2", 2, "DevPC", 0, diagram.BLUE)
        connect("R2", 1, "R3", 0, diagram.PLUM)
        connect("R3", 2, "MidPC", 0, diagram.PLUM)
        connect("R3", 1, "Origin", 0, diagram.AMBER)
    else:
        raise ValueError(f"Unknown lab {lab}")

    doc = {
        "name": name,
        "project_id": uid("project"),
        "revision": 10,
        "type": "topology",
        "version": "3.1.0",
        "auto_start": False,
        "auto_close": True,
        "show_interface_labels": False,
        "zoom": 100,
        "scene_width": 1600,
        "scene_height": 1000,
        "grid_size": 30,
        "drawing_grid_size": 10,
        "show_grid": False,
        "snap_to_grid": False,
        "topology": {
            "computes": [],
            "nodes": nodes,
            "links": links,
            "drawings": [drawing(png, uid, width, height)],
        },
    }
    return doc, images


def write_project(path, doc, images):
    # Write the topology last so an importer cannot discover it before the media.
    files = {"images/QEMU/" + key: data for key, data in sorted(images.items())}
    for node in doc["topology"]["nodes"]:
        if node["node_type"] == "docker":
            # GNS3 preserves this per-node file when assigning fresh IDs on import.
            files[interfaces(node["node_id"])] = DHCP
    files["project.gns3"] = (json.dumps(doc, sort_keys=True, indent=2) + "\n").encode()
    with zipfile.ZipFile(path, "x") as archive:
        for name, value in files.items():
            entry = zipfile.ZipInfo(name)
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(
                entry, value, compress_type=zipfile.ZIP_DEFLATED, compresslevel=6
            )
