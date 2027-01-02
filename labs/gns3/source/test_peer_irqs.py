"""Run on a desktop with Python and a C compiler. All I/O uses temporary files."""

import os
import subprocess
import tempfile
import unittest
from pathlib import Path


class PeerIrqs(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.work = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.work.cleanup)
        cls.binary = Path(cls.work.name) / "peer-irqs"
        source = Path(__file__).resolve().parent / "guest" / "peer-irqs.c"
        subprocess.run(
            [
                os.environ.get("CC", "cc"),
                "-std=gnu99",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-DIRQ_FIXTURE",
                source,
                "-o",
                cls.binary,
            ],
            check=True,
        )

    def exercise(
        self,
        irqs,
        before,
        expected,
        *,
        board="Malta",
        vendor="0x8086",
        mac="02:46:07:14",
        flags="0x1002",
    ):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            (root / "proc").mkdir()
            (root / "proc/cpuinfo").write_text("system type  " + board + "\n")
            for i, irq in enumerate(irqs):
                net = root / "sys/class/net" / f"eth{i}"
                (net / "device").mkdir(parents=True)
                (net / "device/vendor").write_text(vendor + "\n")
                (net / "device/device").write_text("0x100e\n")
                (net / "device/irq").write_text(f"{irq}\n")
                (net / "address").write_text(f"{mac}:05:{i:02x}\n")
                (net / "flags").write_text(flags + "\n")
            (root / "dev").mkdir()
            port = root / "dev/port"
            prefix = bytes([0xA5]) * 0x4D1
            port.write_bytes(prefix + bytes([before]))
            run = subprocess.run(
                [self.binary], cwd=root, capture_output=True, text=True, check=False
            )
            self.assertEqual(run.returncode, int(expected is None), run.stdout)
            self.assertEqual("level verified" in run.stdout, expected is not None)
            value = before if expected is None else expected
            self.assertEqual(port.read_bytes(), prefix + bytes([value]))

    def test_only_assigned_lines(self):
        self.exercise([11, 11], 0x00, 0x08)
        self.exercise([11, 11], 0x08, 0x08)
        self.exercise([11], 0x04, 0x0C, mac="02:46:07:04")
        self.exercise([10], 0x12, 0x16)
        self.exercise([11, 11, 10, 10], 0x10, 0x1C)

    def test_reject_without_writing(self):
        for irqs in ([], [4], [11, 14], [10, 11, 11], [11] * 5):
            with self.subTest(irqs=irqs):
                self.exercise(irqs, 0, None)
        self.exercise([11, 11], 0, None, vendor="0x1022")
        self.exercise([11, 11], 0, None, flags="0x1003")
        self.exercise([11, 11], 0, None, mac="52:54:00:12")
        self.exercise([11, 11], 0, None, board="Other")
        self.exercise([11, 11], 0xFF, None)


if __name__ == "__main__":
    unittest.main()
