"""Build four portable projects offline from a local router build or a release kit."""

import argparse
import hashlib
import json
import os
import shlex
import shutil
import subprocess
import tempfile
from pathlib import Path

from source import diagram, images, topology, verify

HERE = Path(__file__).resolve().parent


def compile_guests(programs):
    # Reuse the repository's uClibc build, or select a complete external SDK.
    root = HERE.parents[1]
    rt = root / "system/uclibc/work"
    ip = root / "system/iproute2/work"
    binprefix = str(rt / "compiler/bin/mipsel-linux-uclibc-")
    runtime = rt / "guest/lib"
    link = ip / "link"
    cc = os.getenv("WNDR_CC")
    if not cc and not (link / "crt1.o").is_file():
        raise SystemExit(
            "Run make system in the repository first, or set WNDR_CC to a complete MIPS little-endian uClibc SDK compiler."
        )
    for name in ("witness", "peer-irqs"):
        flags = ["-Os", "-Wall", "-Wextra", "-std=gnu99", "-march=mips32"]
        source = HERE / "source" / "guest" / (name + ".c")
        out = programs / name
        if cc:
            subprocess.run(
                [
                    cc,
                    *flags,
                    source,
                    *shlex.split(os.getenv("WNDR_LDFLAGS", "")),
                    "-s",
                    "-o",
                    out,
                ],
                check=True,
            )
        else:
            gcc = binprefix + "gcc"
            include = subprocess.check_output(
                [gcc, "-print-file-name=include"], text=True
            ).strip()
            obj = programs / (name + ".o")
            subprocess.run(
                [
                    gcc,
                    *flags,
                    "-mhard-float",
                    "-mfp32",
                    "-fPIC",
                    "-fno-stack-protector",
                    "-nostdinc",
                    "-isystem",
                    ip / "sys",
                    "-isystem",
                    include,
                    "-c",
                    source,
                    "-o",
                    obj,
                ],
                check=True,
            )
            subprocess.run(
                [
                    binprefix + "ld",
                    "-s",
                    "-m",
                    "elf32ltsmip",
                    "-z",
                    "noexecstack",
                    "-rpath-link",
                    runtime,
                    "--dynamic-linker=/lib/ld-uClibc.so.0",
                    link / "crt1.o",
                    link / "crti.o",
                    link / "crtbegin.o",
                    obj,
                    "--start-group",
                    link / "libgcc.a",
                    link / "libgcc_s.so",
                    runtime / "libc.so.0",
                    "--end-group",
                    link / "crtend.o",
                    link / "crtn.o",
                    "-o",
                    out,
                ],
                check=True,
            )
            obj.unlink()
        elf = out.read_bytes()
        if elf[:6] != b"\x7fELF\x01\x01" or elf[18:20] != b"\x08\x00":
            raise SystemExit(f"{name} must be a little-endian MIPS ELF32 program.")


def render(lab, path):
    subprocess.run(
        [
            "inkscape",
            "--pipe",
            "--export-area-page",
            "--export-type=png",
            "--export-filename=" + str(path),
        ],
        input=topology.background(lab).encode(),
        check=True,
    )
    return path.read_bytes()


def build(kit, out):
    if out.exists():
        raise SystemExit("Choose a new output directory.")
    if out.is_relative_to(HERE / "source"):
        raise SystemExit("Choose an output directory outside the lab sources.")
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        work = Path(tmp)
        stage, programs = work / "labs", work / "programs"
        stage.mkdir()
        programs.mkdir()
        template = json.loads((HERE / "source/layout.json").read_text())
        if kit is None:
            template["images"], media = images.read_build(
                HERE.parents[1], work, stage / "LICENSES"
            )
        else:
            media = images.read_kit(kit, template["images"], stage / "LICENSES")
        base = list(images.runtime(media[template["images"]["initrd"]]))
        compile_guests(programs)
        for name in topology.PROJECTS:
            lab = name[:2]
            peers = images.peer_image(base, programs, lab)
            background = render(lab, work / (name + ".png"))
            doc, files = topology.project(name, template, media, peers, background)
            topology.write_project(stage / (name + ".gns3project"), doc, files)
            if lab in ("01", "02"):
                topo = doc["topology"]
                svg = diagram.artwork(lab == "02", topo["nodes"], topo["links"])
                (stage / (name.lower() + ".svg")).write_text(svg, encoding="utf-8")
        verify.check(stage)
        shutil.copytree(
            HERE / "source",
            stage / "source",
            ignore=shutil.ignore_patterns("__pycache__", "*.pyc"),
        )
        for name in ("README.md", "build-labs.py"):
            shutil.copyfile(HERE / name, stage / name)
        lines = [
            hashlib.sha256(p.read_bytes()).hexdigest()
            + "  "
            + p.relative_to(stage).as_posix()
            + "\n"
            for p in sorted(stage.rglob("*"))
            if p.is_file()
        ]
        (stage / "SHA256SUMS").write_text("".join(lines))
        stage.rename(out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    inputs = parser.add_mutually_exclusive_group(required=True)
    inputs.add_argument(
        "--from-build", action="store_true", help="use this checkout's make outputs"
    )
    inputs.add_argument(
        "kit", nargs="?", type=Path, help="OpenWNDR-2026-GNS3.zip from v1.0.0"
    )
    parser.add_argument("output", type=Path, help="new output directory")
    args = parser.parse_args()
    build(args.kit.resolve() if args.kit else None, args.output.resolve())
