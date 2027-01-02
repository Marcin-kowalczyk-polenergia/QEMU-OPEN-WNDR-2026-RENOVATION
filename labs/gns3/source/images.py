"""Read the router images and reuse their runtime for the small Malta guests."""

import gzip
import hashlib
import io
import shutil
import stat
import subprocess
import zipfile
from pathlib import Path

KIT_SHA256 = "c22cd4978c888988e38f928d9dbd1470525b9f19f23ae66ed5c33035b43ea42f"
GUEST = Path(__file__).with_name("guest")


def register(media, prefix, data, extension):
    """Keep different local builds distinct in GNS3's shared image directory."""
    digest = hashlib.sha256(data).hexdigest()[:16]
    filename = f"{prefix}-{digest}.{extension}"
    media[filename] = data
    return filename


def read_build(root, work, licenses):
    """Use only the two make outputs and a new, independent settings disk."""
    kernel = root / "build/vmlinux"
    initrd = root / "build/router.cpio"
    if not kernel.is_file() or not initrd.is_file():
        raise SystemExit("Run make from the repository root before using --from-build.")
    elf, ram = kernel.read_bytes(), initrd.read_bytes()
    if elf[:6] != b"\x7fELF\x01\x01" or elf[18:20] != b"\x08\x00":
        raise ValueError("Expected a little-endian MIPS ELF32 kernel in build/vmlinux")
    required = {"init", "bin/busybox", "router/dhcp/udhcpc", "rehost/platform"}
    if required.difference(name for name, _, _ in entries(ram)):
        raise ValueError("Expected an Open WNDR initramfs in build/router.cpio")

    # create-disk.sh works beside its own file. Never read or replace the
    # checkout's local/state.ext4, even if a router is already running there.
    factory = work / "factory"
    factory.mkdir()
    shutil.copyfile(root / "create-disk.sh", factory / "create-disk.sh")
    subprocess.run(["sh", "create-disk.sh"], cwd=factory, check=True)
    subprocess.run(
        [
            "qemu-img",
            "convert",
            "-f",
            "raw",
            "-O",
            "qcow2",
            "local/state.ext4",
            "state.qcow2",
        ],
        cwd=factory,
        check=True,
    )
    shutil.copytree(root / "LICENSES", licenses)

    media = {}
    disk = (factory / "state.qcow2").read_bytes()
    names = {
        "kernel_image": register(media, "wndr-local", elf, "elf"),
        "initrd": register(media, "wndr-local", ram, "cpio.gz"),
        "hda_disk_image": register(media, "wndr-local", disk, "qcow2"),
    }
    return names, media


def read_kit(path, media, licenses):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != KIT_SHA256:
        raise ValueError("Expected the OpenWNDR-2026-GNS3.zip v1.0.0 release asset")
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        prefix = "OpenWNDR-2026-GNS3/reference/LICENSES/"
        for name in archive.namelist():
            if name.startswith(prefix) and not name.endswith("/"):
                target = licenses / name.removeprefix(prefix)
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(archive.read(name))
        return {
            name: archive.read("OpenWNDR-2026-GNS3/images/" + name)
            for name in media.values()
        }


def entries(archive):
    """Read the kernel's newc archive, including device metadata and symlinks."""
    raw = gzip.decompress(archive)
    pos = 0
    while pos + 110 <= len(raw):
        if raw[pos : pos + 6] != b"070701":
            raise ValueError("Expected newc initramfs")
        fields = [int(raw[j : j + 8], 16) for j in range(pos + 6, pos + 110, 8)]
        pos += 110
        name = raw[pos : pos + fields[11] - 1].decode()
        if name == "TRAILER!!!":
            return
        pos = (pos + fields[11] + 3) & ~3
        data = raw[pos : pos + fields[6]]
        pos = (pos + fields[6] + 3) & ~3
        yield name.removeprefix("./"), fields, data
    raise ValueError("Incomplete initramfs")


def ramdisk(items):
    output = bytearray()
    for name, metadata, data in [*items, ("TRAILER!!!", [0] * 13, b"")]:
        key = name.encode() + b"\0"
        fields = metadata.copy()
        fields[6], fields[11] = len(data), len(key)
        output.extend(b"070701" + b"".join(b"%08X" % f for f in fields) + key)
        output.extend(bytes(-len(output) % 4))
        output.extend(data)
        output.extend(bytes(-len(output) % 4))
    output.extend(bytes(-len(output) % 512))
    return gzip.compress(bytes(output), compresslevel=9, mtime=0)


def runtime(router):
    # Keep the loader, utilities, device nodes and certificates. Peers do
    # not run the management panel, Tor or the router's startup scripts.
    keep = {
        "bin",
        "sbin",
        "usr",
        "usr/bin",
        "usr/sbin",
        "lib",
        "dev",
        "tmp",
        "proc",
        "sys",
        "etc",
        "etc/ssl",
        "etc/ssl/certs",
        "etc/ssl/cert.pem",
        "etc/ssl/certs/ca-certificates.crt",
        "etc/resolv.conf",
        "rehost",
        "rehost/platform",
        "router",
        "router/dhcp",
        "router/dhcp/udhcpd",
        "router/dhcp/udhcpc",
        "usr/sbin/brctl",
        "usr/sbin/ip",
        "usr/bin/awk",
        "usr/bin/tail",
        "usr/bin/tr",
        "var",
        "etc/group",
    }
    for name, fields, data in entries(router):
        if name == "lib/librehost-nvram-shared.so":
            continue
        if name in keep or name.startswith(("lib/", "dev/", "sbin/", "bin/")):
            yield name, fields, data


def peer_image(base, programs, lab):
    """Install exactly one lab command and only the roles needed by this project."""
    files = {
        "init": GUEST / "init",
        "lease": GUEST / "lease",
        "bin/peer-irqs": programs / "peer-irqs",
    }
    if lab == "03":
        files["bin/lab"] = GUEST / "internet"
    else:
        files["bin/witness"] = programs / "witness"
        if lab == "04":
            files["bin/lab"] = GUEST / "cascade"
            files["roles"] = GUEST / "cascade-roles"
        else:
            files["bin/lab"] = GUEST / "lab"
            files["roles"] = GUEST / "bench-roles"
            files["campus.conf"] = GUEST / "campus.conf"
            if lab == "02":
                files["bin/transit"] = GUEST / "transit"
    items = list(base)
    for inode, (name, path) in enumerate(files.items(), start=30000):
        mode = stat.S_IFREG | (0o644 if name in {"roles", "campus.conf"} else 0o755)
        fields = [inode, mode, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0]
        items.append((name, fields, path.read_bytes()))
    return ramdisk(items)
