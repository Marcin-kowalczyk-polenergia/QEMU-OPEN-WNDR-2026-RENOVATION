"""Exercise the portable project format without starting VMs or using the network."""

import json
import tempfile
import unittest
import zipfile
from pathlib import Path

from source import images, topology, verify


class ProjectTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.archive = self.root / "test.gns3project"
        self.layout = json.loads(Path(__file__).with_name("layout.json").read_text())

    def project(self, lab):
        # Only the archive layout is under test. No executable images are needed.
        for program in ("witness", "peer-irqs"):
            (self.root / program).write_bytes(program.encode())
        peers = images.peer_image([], self.root, lab)
        media = {name: name.encode() for name in self.layout["images"].values()}
        name = next(item for item in topology.PROJECTS if item.startswith(lab))
        return topology.project(name, self.layout, media, peers, b"")

    def test_browser_is_a_dhcp_client_on_lan2(self):
        doc, media = self.project("03")
        topology.write_project(self.archive, doc, media)
        verify.check_project(self.archive, "03", (4, 3))
        nodes = {n["name"]: n for n in doc["topology"]["nodes"]}
        browser = nodes["Firefox"]
        self.assertEqual(browser["node_type"], "docker")
        self.assertEqual(browser["console_type"], "vnc")
        self.assertEqual(
            browser["properties"], {"image": "gns3/webterm:latest", "adapters": 1}
        )
        config = f"project-files/docker/{browser['node_id']}/etc/network/interfaces"
        with zipfile.ZipFile(self.archive) as archive:
            self.assertEqual(archive.read(config), b"auto eth0\niface eth0 inet dhcp\n")

    def test_wrong_browser_port_is_rejected(self):
        doc, media = self.project("03")
        for link in doc["topology"]["links"]:
            for end in link["nodes"]:
                if end["adapter_number"] == 2:
                    end["adapter_number"] = 3
        topology.write_project(self.archive, doc, media)
        with self.assertRaisesRegex(ValueError, "LAN2"):
            verify.check_project(self.archive, "03", (4, 3))

    def test_offline_labs_reject_browser(self):
        doc, media = self.project("01")
        doc["topology"]["nodes"][0]["node_type"] = "docker"
        topology.write_project(self.archive, doc, media)
        with self.assertRaisesRegex(ValueError, "unexpected network device"):
            verify.check_project(self.archive, "01", (5, 5))

    def test_missing_local_build_never_falls_back_to_kit(self):
        with self.assertRaisesRegex(SystemExit, "make"):
            images.read_build(self.root, self.root, self.root / "LICENSES")

    def test_local_image_names_follow_contents(self):
        media = {}
        a = images.register(media, "wndr-local", b"alpha", "elf")
        b = images.register(media, "wndr-local", b"beta", "elf")
        self.assertNotEqual(a, b)
        self.assertEqual(images.register(media, "wndr-local", b"alpha", "elf"), a)
        self.assertEqual(media, {a: b"alpha", b: b"beta"})
