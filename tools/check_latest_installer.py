"""Exercise a next-release factory kit and reject missing or mismatched release assets."""
import hashlib
from io import BytesIO
import json
import os
from pathlib import Path
import tempfile
import unittest
from zipfile import ZipFile

from build_usb_probe import ASSET, BASE, LEGACY_BASE, TARGET, copy_first_install


class LatestInstaller(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.firmware = Path(os.environ.get("COMPANION_USB_SITE", ".build/usb-site")) / "firmware"

    def fixture(self, version, different_app=False, base=BASE):
        tag = "v" + version
        folder = self.root / "releases" / version
        folder.mkdir(parents=True)
        app = bytearray(512)
        app[0] = 0xe9
        app[12] = 9
        app[32:36] = bytes.fromhex("3254cdab")
        app[176:208] = hashlib.sha256(version.encode()).digest()
        app[240:] = f"DIAL/{TARGET}/release/{version}\0".encode()
        app = bytes(app)
        sha = hashlib.sha256(app).hexdigest()
        manifest = dict(format=2, target=TARGET, version=version, size=len(app), sha256=sha,
                        url=f"{base}/download/{tag}/{ASSET}")
        with BytesIO() as buffer:
            with ZipFile(buffer, "w") as kit:
                for name in ("bootloader.bin", "selector.bin", "partitions.bin"):
                    kit.writestr(name, (self.firmware / name).read_bytes())
                kit.writestr("app.bin", app[:-1] if different_app else app)
            files = {ASSET: app, "companion.json": json.dumps(manifest).encode(),
                     f"first-usb-{version}.zip": buffer.getvalue()}
        assets = []
        for name, data in files.items():
            (folder / name).write_bytes(data)
            assets.append(dict(name=name, size=len(data), digest="sha256:" + hashlib.sha256(data).hexdigest()))
        return dict(tag_name=tag, assets=assets), app

    def test_two_releases_without_updating_the_installer(self):
        out = self.root / "published"
        for version in ["1.2.3", "1.2.4"]:
            release, app = self.fixture(version)
            copy_first_install(out, self.root, release)
            info = json.loads((out / "release.json").read_text())
            self.assertEqual(info["version"], version)
            self.assertEqual(info["buildId"], app[176:208].hex()[:9])
            self.assertEqual((out / "app.bin").read_bytes(), app)

    def test_pre_rename_manifest_and_new_namespace(self):
        out = self.root / "published"
        old, app = self.fixture("0.1.13", base=LEGACY_BASE)
        copy_first_install(out, self.root, old)
        self.assertEqual((out / "app.bin").read_bytes(), app)
        new, _ = self.fixture("0.1.14", base=LEGACY_BASE)
        with self.assertRaisesRegex(ValueError, "App and manifest do not match"):
            copy_first_install(out, self.root, new)

    def test_new_release_never_falls_back_to_an_older_kit(self):
        out = self.root / "published"
        old, app = self.fixture("1.2.3")
        copy_first_install(out, self.root, old)
        new, _ = self.fixture("1.2.4", different_app=True)
        with self.assertRaisesRegex(ValueError, "Factory and OTA apps differ"):
            copy_first_install(out, self.root, new)
        new["assets"].pop()
        with self.assertRaisesRegex(ValueError, "no verified first-usb-1.2.4.zip"):
            copy_first_install(out, self.root, new)
        self.assertEqual((out / "app.bin").read_bytes(), app)


if __name__ == "__main__":
    unittest.main()
