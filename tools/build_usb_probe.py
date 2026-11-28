"""Build the static USB connection checker in .build/usb-site."""
from setup_assets import write_usb_settings
import hashlib
import shutil
import tarfile
import zipfile
from io import BytesIO
from pathlib import Path
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = "esptool-js-0.7.1.tgz"
DIGEST = ("bf0d62b13e51387829466306df2e81f3575c79e67b3b55a1175c74e6a15b0251"
          "fc37437fa4e42a383cc92c0fb7ea509b3970b0d3a880e0259cb72ad043b55e48")


def copy_first_install(output, build):
    kit = build / "first-usb-0.1.5.zip"
    app = build / "releases/0.1.8/waveshare-esp32-s3-knob-touch-lcd-1.8.bin"
    def pinned(path, url, sha):
        data = path.read_bytes() if path.is_file() else urlopen(url, timeout=45).read()
        if hashlib.sha256(data).hexdigest() != sha:
            raise ValueError(f"Unexpected digest for {path.name}")
        return data
    archive = pinned(kit, "https://github.com/colombod/dnd-companion-firmware/releases/download/v0.1.5/first-usb-0.1.5.zip",
                     "b0f27986f2f9cfd678623dd0c13dd4fe6c5b45b985ed166b99aa1847f0dab9c2")
    app_bytes = pinned(app, "https://github.com/colombod/dnd-companion/releases/download/v0.1.8/" + app.name,
                       "6550ac90beede667c3acfc547ba81085a530035ae936ec04353790b66f2d84db")
    output.mkdir(exist_ok=True)
    with zipfile.ZipFile(BytesIO(archive)) as z:
        for member, name in [("Companion.ino.bootloader.bin", "bootloader.bin"),
                             ("Companion.ino.partitions.bin", "partitions.bin"), ("boot_app0.bin", "selector.bin")]:
            (output / name).write_bytes(z.read(member))
    (output / "app.bin").write_bytes(app_bytes)


def build_site(output):
    build = ROOT / ".build"
    build.mkdir(exist_ok=True)
    cached = build / PACKAGE
    if cached.exists():
        data = cached.read_bytes()
    else:
        with urlopen(f"https://registry.npmjs.org/esptool-js/-/{PACKAGE}", timeout=30) as response:
            data = response.read()
    if hashlib.sha512(data).hexdigest() != DIGEST:
        raise SystemExit(f"Integrity check failed for {PACKAGE}")
    if not cached.exists():
        cached.write_bytes(data)

    output.mkdir(exist_ok=True)
    with tarfile.open(fileobj=BytesIO(data), mode="r:gz") as archive:
        for member, filename in [("bundle.js", "esptool.js"), ("LICENSE", "esptool-LICENSE")]:
            with archive.extractfile("package/" + member) as source:
                (output / filename).write_bytes(source.read())
    for name in ["index.html", "setup.html", "setup.mjs", "setup-port.mjs", "settings-api.mjs", "factory.mjs", "factory-ui.mjs", "probe.mjs", "site.mjs", "update.mjs", "style.css", "dial-end.svg"]:
        shutil.copyfile(ROOT / "usb" / name, output / name)
    for source in ["guide-hero.webp", "fonts/instrument-serif.woff2", "fonts/instrument-serif-italic.woff2", "fonts/OFL-InstrumentSerif.txt"]:
        shutil.copyfile(ROOT / "guide" / source, output / Path(source).name)
    for source, name in [("pool-total.png","dice-tray.png"), ("picker-empty.png","character-picker.png")]:
        shutil.copyfile(ROOT / "docs/screens/guide" / source, output / name)
    shutil.copyfile(ROOT / "firmware/phone/setup.css", output / "setup-form.css")
    write_usb_settings(ROOT, output)
    copy_first_install(output / "firmware", build)
    shutil.copyfile(ROOT / "docs/screens/art/dragon-eye.jpg", output / "dragon-eye.jpg")
    print(f"USB connection checker built in {output}")


if __name__ == "__main__":
    build_site(ROOT / ".build/usb-site")
