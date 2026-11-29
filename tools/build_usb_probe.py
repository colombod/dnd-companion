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
    kit_name = "first-usb-0.1.10.zip"
    cached = build / "releases/0.1.10" / kit_name
    if cached.is_file():
        data = cached.read_bytes()
    else:
        url = f"https://github.com/colombod/dnd-companion/releases/download/v0.1.10/{kit_name}"
        with urlopen(url, timeout=60) as response:
            data = response.read()
    if hashlib.sha256(data).hexdigest() != "f7e26c1975cec45c0c4c13fb7eb9fa1909580e560892a482d961e898078a36e3":
        raise ValueError(f"Unexpected digest for {kit_name}")
    output.mkdir(exist_ok=True)
    with zipfile.ZipFile(BytesIO(data)) as kit:
        for name in ("app.bin", "bootloader.bin", "partitions.bin", "selector.bin"):
            (output / name).write_bytes(kit.read(name))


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
    for source, name in [("dice-rolling.png","dice-tray.png"), ("picker-empty.png","character-picker.png")]:
        shutil.copyfile(ROOT / "docs/screens/guide" / source, output / name)
    shutil.copyfile(ROOT / "firmware/phone/setup.css", output / "setup-form.css")
    write_usb_settings(ROOT, output)
    copy_first_install(output / "firmware", build)
    shutil.copyfile(ROOT / "docs/screens/art/dragon-eye.jpg", output / "dragon-eye.jpg")
    print(f"USB connection checker built in {output}")


if __name__ == "__main__":
    build_site(ROOT / ".build/usb-site")
