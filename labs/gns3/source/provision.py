"""Create two isolated settings disks using the actual Open WNDR console."""

import os
import select
import shlex
import subprocess as sp
import tempfile
import time
from pathlib import Path


def provision(d, spec, lan, wan, gw, i):
    cmd = [
        "qemu-system-mipsel",
        *shlex.split(spec["options"]),
        "-m",
        str(spec["ram"]),
        "-display",
        "none",
        "-monitor",
        "none",
        "-serial",
        "stdio",
        "-no-reboot",
        "-kernel",
        "kernel",
        "-initrd",
        "router",
        "-drive",
        "file=state.qcow2,if=ide,format=qcow2",
        "-append",
        spec["kernel_command_line"] + " quiet",
        "-device",
        "pci-bridge,id=pci-bridge1,chassis_nr=1,shpc=off",
    ]
    # A separate empty hub for each NIC keeps provisioning entirely offline.
    for adapter in spec["custom_adapters"]:
        n = adapter["adapter_number"]
        mac = adapter["mac_address"]
        cmd += [
            "-netdev",
            f"hubport,id=n{n},hubid={n}",
            "-device",
            f"e1000,bus=pci-bridge1,addr={n},netdev=n{n},mac={mac}",
        ]
    with sp.Popen(cmd, cwd=d, stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.STDOUT) as proc:

        def read(marker):
            buf = b""
            end = time.monotonic() + 60
            while marker not in buf:
                if time.monotonic() > end:
                    raise RuntimeError("timeout " + repr(buf[-250:]))
                if not select.select([proc.stdout], [], [], 1)[0]:
                    continue
                x = os.read(proc.stdout.fileno(), 10000)
                if not x:
                    raise RuntimeError("eof " + repr(buf[-550:]))
                buf += x
                if b"Apply failed" in buf or b"nvram panel: " in buf:
                    raise RuntimeError(buf[-300:])
            return buf.decode(errors="replace").replace("\r", "")

        try:
            banner = read(b"# ")
            if "Router startup failed" in banner:
                raise RuntimeError(banner[-450:])

            def send(command):
                proc.stdin.write((command + "\n").encode())
                proc.stdin.flush()

            # Split the end marker so the serial echo cannot satisfy read().
            send(
                f"nvram panel wan static {wan}.15/24 {wan}.{gw} dns={wan}.{gw}; echo status=$? E''ND"
            )
            reply = read(b"END")
            if "status=0 END" not in reply:
                raise RuntimeError(reply[-450:])
            start, end = (15, 19) if i == 2 else (100, 110)
            send(
                f"nvram panel lan set name=WNDR-R{i} ip={lan}.1/24 first={lan}.{start} last={lan}.{end} dhcp=on reboot"
            )
            reply = read(b"Restarting system")
            if proc.wait(25) != 0:
                raise RuntimeError(reply[-450:])
        finally:
            if proc.poll() is None:
                proc.kill()


def settings(spec, kernel, router, factory, i):
    with tempfile.TemporaryDirectory() as work:
        d = Path(work)
        for name, blob in [
            ("kernel", kernel),
            ("router", router),
            ("state.qcow2", factory),
        ]:
            (d / name).write_bytes(blob)
        args = {2: ("10.12.0", "10.23.0", 1), 3: ("10.23.0", "10.30.0", 10)}
        print(f"Configuring R{i} with its own factory disk in QEMU", flush=True)
        provision(d, spec, *args[i], i)
        sp.run(["qemu-img", "check", "-f", "qcow2", "state.qcow2"], cwd=d, check=True)
        return (d / "state.qcow2").read_bytes()
