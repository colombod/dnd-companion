"""Package a factory installer from the release app and the pinned ESP32-S3 boot files."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from tempfile import NamedTemporaryFile
import zipfile

from firmware_release import ASSET, TARGET, valid_version

BOOT_FILES = {
    "bootloader.bin": ("Companion.ino.bootloader.bin", "57be7946f0ada18ae40cb1fa1e6794ac903bd97ccc0de06e0291fd2a93431e84"),
    "partitions.bin": ("Companion.ino.partitions.bin", "ace02503447d0f470692e65fa76002f2d77a92dc81cd3813d8aa66718d716da9"),
    "selector.bin": ("boot_app0.bin", "f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0"),
}
FLASH_ARGS = b"--flash-mode dio --flash-freq 80m --flash-size 16MB\n0x0 bootloader.bin\n0x8000 partitions.bin\n0xe000 selector.bin\n0x10000 app.bin\n"


def build(release, objects):
    manifest = json.loads((release / "companion.json").read_text())
    version = manifest["version"]
    app = (release / ASSET).read_bytes()
    if (not valid_version(version) or manifest["target"] != TARGET or len(app) != manifest["size"]
            or hashlib.sha256(app).hexdigest() != manifest["sha256"]
            or f"DIAL/{TARGET}/release/{version}\0".encode() not in app):
        raise ValueError("The app does not match its release manifest.")
    files = {"app.bin": app, "flash_args": FLASH_ARGS}
    for name, (source, expected) in BOOT_FILES.items():
        data = (objects / source).read_bytes()
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError(f"Unexpected ESP32 core or board layout in {source}")
        if name == "selector.bin":
            # NEW app0 receives the normal first-boot check. A factory unit has no previous app.
            selector = bytearray(data)
            struct.pack_into("<I", selector, 24, 0)
            selector[4096:] = b"\xff" * 4096
            data = bytes(selector)
        files[name] = data
    dest = release / f"first-usb-{version}.zip"
    with NamedTemporaryFile(dir=release, delete=False) as temp:
        staging = Path(temp.name)
    try:
        with zipfile.ZipFile(staging, "w") as archive:
            for name, data in sorted(files.items()):
                entry = zipfile.ZipInfo(name)
                entry.create_system = 3
                entry.external_attr = 0o100644 << 16
                archive.writestr(entry, data)
        staging.replace(dest)
    finally:
        staging.unlink(missing_ok=True)
    print(f"{dest}  SHA-256 {hashlib.sha256(dest.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("release", type=Path, help="Directory containing the packaged release manifest and app")
    parser.add_argument("--objects", type=Path, default=Path(".build/objects"))
    args = parser.parse_args()
    build(args.release, args.objects)
