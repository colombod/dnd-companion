"""Build the static USB connection checker in .build/usb-site."""
from setup_assets import write_usb_settings
from build_first_usb import BOOT_FILES
from firmware_release import ASSET, BASE, LEGACY_BASE, SLOT_SIZE, TARGET, valid_version
import hashlib
import json
import os
import re
import shutil
import tarfile
import zipfile
from io import BytesIO
from pathlib import Path
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = "esptool-js-0.7.1.tgz"
DIGEST = ("bf0d62b13e51387829466306df2e81f3575c79e67b3b55a1175c74e6a15b0251"
          "fc37437fa4e42a383cc92c0fb7ea509b3970b0d3a880e0259cb72ad043b55e48")


def latest_release():
    headers = {"Accept": "application/vnd.github+json", "User-Agent": "Questwheel-Pages"}
    if os.environ.get("GH_TOKEN"):
        headers["Authorization"] = "Bearer " + os.environ["GH_TOKEN"]
    url = "https://api.github.com/repositories/1473703236/releases/latest"
    with urlopen(Request(url, headers=headers), timeout=45) as response:
        release = json.load(response)
    version = release["tag_name"].removeprefix("v")
    if (release["draft"] or release["prerelease"] or release["tag_name"] != "v" + version
            or not valid_version(version)):
        raise ValueError("Expected a stable player firmware release")
    return release


def copy_first_install(output, build, release):
    tag = release["tag_name"]
    version = tag[1:]
    assets = {asset["name"]: asset for asset in release["assets"]}

    def verified_file(name):
        asset = assets.get(name)
        if not asset or not re.fullmatch(r"sha256:[0-9a-f]{64}", asset.get("digest") or ""):
            raise ValueError(f"{tag} has no verified {name} release asset")
        cached = build / "releases" / version / name
        if cached.is_file():
            data = cached.read_bytes()
        else:
            with urlopen(asset["browser_download_url"], timeout=60) as response:
                data = response.read()
        if len(data) != asset["size"] or "sha256:" + hashlib.sha256(data).hexdigest() != asset["digest"]:
            raise ValueError(f"{tag} checksum mismatch for {name}")
        return data

    kit_name = f"first-usb-{version}.zip"
    manifest = json.loads(verified_file("companion.json"))
    app = verified_file(ASSET)
    app_hash = hashlib.sha256(app).hexdigest()
    manifest_urls = {f"{BASE}/download/{tag}/{ASSET}"}
    if tuple(map(int, version.split("."))) <= (0, 1, 13):
        manifest_urls.add(f"{LEGACY_BASE}/download/{tag}/{ASSET}")
    if (manifest.get("format") != 2 or manifest.get("target") != TARGET or manifest.get("version") != version
            or manifest.get("size") != len(app) or manifest.get("sha256") != app_hash
            or manifest.get("url") not in manifest_urls
            or not 208 <= len(app) <= SLOT_SIZE or app[0] != 0xe9
            or app[12:14] != b"\x09\x00" or app[32:36] != b"\x32\x54\xcd\xab"
            or f"DIAL/{TARGET}/release/{version}\0".encode() not in app):
        raise ValueError(f"App and manifest do not match {tag} on the reference board")
    kit_bytes = verified_file(kit_name)
    output.mkdir(exist_ok=True)
    with zipfile.ZipFile(BytesIO(kit_bytes)) as kit:
        if kit.getinfo("app.bin").file_size != len(app) or kit.read("app.bin") != app:
            raise ValueError(f"Factory and OTA apps differ for {tag}")
        expected_boot = {name: sha for name, (_, sha) in BOOT_FILES.items()}
        expected_boot["selector.bin"] = "7c0e7928b9f8d90fd5b0d4dcf7bf325674bf4367576345e4789c032e5475741f"
        for name, sha in expected_boot.items():
            if kit.getinfo(name).file_size > 0x8000:
                raise ValueError(f"Unexpected factory layout for {name}")
            data = kit.read(name)
            if hashlib.sha256(data).hexdigest() != sha:
                raise ValueError(f"Unsupported factory layout in {name}")
            (output / name).write_bytes(data)
    (output / "app.bin").write_bytes(app)
    descriptor = dict(version=version, buildId=app[176:208].hex()[:9], size=len(app), sha256=app_hash,
                      md5=hashlib.md5(app).hexdigest(), kitSha256=hashlib.sha256(kit_bytes).hexdigest())
    (output / "release.json").write_text(json.dumps(descriptor, indent=2) + "\n")


def build_site(output, release=None):
    release = latest_release() if release is None else release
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
    for name in ["index.html", "setup.html", "setup.mjs", "setup-port.mjs", "settings-api.mjs", "character.html", "character.mjs", "character-file.mjs", "factory.mjs", "factory-ui.mjs", "player-data.mjs", "player-data-ui.mjs", "probe.mjs", "site.mjs", "update.mjs", "style.css", "dial-end.svg"]:
        shutil.copyfile(ROOT / "usb" / name, output / name)
    for source in ["guide-hero.webp", "fonts/instrument-serif.woff2", "fonts/instrument-serif-italic.woff2", "fonts/OFL-InstrumentSerif.txt"]:
        shutil.copyfile(ROOT / "guide" / source, output / Path(source).name)
    for source, name in [("dice-rolling.png","dice-tray.png"), ("picker-empty.png","character-picker.png")]:
        shutil.copyfile(ROOT / "docs/screens/guide" / source, output / name)
    shutil.copyfile(ROOT / "firmware/phone/setup.css", output / "setup-form.css")
    write_usb_settings(ROOT, output)
    copy_first_install(output / "firmware", build, release)
    page = output / "index.html"
    page.write_text(page.read_text().replace("@FACTORY_VERSION@", release["tag_name"][1:]))
    shutil.copyfile(ROOT / "docs/screens/art/dragon-eye.jpg", output / "dragon-eye.jpg")
    print(f"USB connection checker built in {output}")


if __name__ == "__main__":
    build_site(ROOT / ".build/usb-site")
