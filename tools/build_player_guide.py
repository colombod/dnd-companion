"""Build the local preview, or render the published firmware tags for GitHub Pages."""
import argparse
from html import escape
from html.parser import HTMLParser
from pathlib import Path
import re
import shutil
from string import Template
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import unquote, urlsplit

from build_usb_probe import build_site as build_usb_checker, latest_release

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / ".build"
RELEASE_API = "repositories/1473703236/releases"
VERSION = re.compile(r"(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)")
GUIDE = ROOT / "guide"
ASSET = re.compile(r"!\[[^\]]*\]\((screens/guide/[a-z0-9-]+\.(?:png|webp))\)")
# Development tags before the first player release have no published manual.
FIRST_PLAYER_RELEASE = (0, 1, 11)
INSTALL_REVISIONS = {"v0.1.11": "refs/tags/guide-v0.1.11-player-data.1"}
PLAY_REVISIONS = {
    "v0.1.11": "refs/tags/guide-v0.1.11-player-data.1",
    "v0.1.14": "refs/tags/guide-v0.1.14-character-import.1",
}


class PageLinks(HTMLParser):
    def __init__(self):
        super().__init__()
        self.ids = set()
        self.urls = []

    def handle_starttag(self, tag, attrs):
        for name, value in attrs:
            if name == "id":
                self.ids.add(value)
            if name in {"href", "src", "poster"} and value:
                self.urls.append(value)


def check_links(site):
    site = site.resolve()
    pages = {}
    for path in site.rglob("*.html"):
        page_links = PageLinks()
        page_links.feed(path.read_text())
        pages[path] = page_links
    for path, links in pages.items():
        for url in links.urls:
            ref = urlsplit(url)
            if ref.scheme or ref.netloc:
                continue
            target = (path.parent / unquote(ref.path)).resolve() if ref.path else path
            if not target.is_relative_to(site) or not target.is_file():
                raise ValueError(f"Broken link in {path.name}: {url}")
            if ref.fragment and (target not in pages or unquote(ref.fragment) not in pages[target].ids):
                raise ValueError(f"Missing section in {path.name}: {url}")


def content(path, revision):
    if revision is None:
        return (ROOT / path).read_bytes()
    return subprocess.check_output(["git", "show", f"{revision}:{path}"], cwd=ROOT)


def released_tags():
    tags = subprocess.check_output([
        "gh", "api", "--paginate", RELEASE_API,
        "--jq", ".[] | select(.draft == false and .prerelease == false) | .tag_name",
    ], text=True).splitlines()
    tags = [tag for tag in tags if tag.startswith("v") and VERSION.fullmatch(tag[1:])
            and tuple(map(int, tag[1:].split("."))) >= FIRST_PLAYER_RELEASE]
    if not tags:
        raise SystemExit("No published stable firmware releases. Use --preview for a local guide.")
    return sorted(tags, key=lambda tag: tuple(map(int, tag[1:].split("."))), reverse=True)


def page(target, prefix, title, body, nav):
    template = Template((GUIDE / "page.html").read_text())
    target.write_text(template.substitute(prefix=prefix, title=escape(title), body=body, nav=nav))


def release_highlight(features, version):
    headings = re.findall(r"^## What’s new in (.+)$", features, re.MULTILINE)
    if headings != [version]:
        raise ValueError(f"Keep one release highlight for {version} in docs/FEATURES.md")
    paragraph = features.partition(f"## What’s new in {version}\n")[2].strip().split("\n\n", 1)[0]
    if not paragraph or paragraph.startswith("#"):
        raise ValueError(f"Missing release highlight text for {version}")
    return paragraph


def render_version(output, tag, latest_tag=None):
    release = f"refs/tags/{tag}" if tag else None
    version = content("firmware/VERSION", release).decode().strip()
    if not VERSION.fullmatch(version) or (tag and tag != "v" + version):
        raise ValueError(f"Firmware version {version!r} does not match {tag!r}")
    path = f"guide/v{version}" if tag else f"preview/v{version}"
    directory = output / path
    directory.mkdir(parents=True)
    label = f"Firmware {version}" if tag else f"Firmware {version} · development preview"
    guides = [
        ("docs/MANUAL.md", "index.html", "Player manual", False),
        ("docs/INSTALL.md", "install.html", "Installation", False),
        ("docs/FEATURES.md", "features.html", "Supported features", True),
        ("docs/RULES.md", "rules.html", "Rules coverage", True),
    ]
    pages = {}
    assets = {}
    highlight = None
    for source, filename, title, excerpt in guides:
        revisions = INSTALL_REVISIONS if filename == "install.html" else PLAY_REVISIONS
        revision = revisions.get(tag, release)
        body = content(source, revision).decode()
        # Published tags keep their original controls and screenshots. Resolve their live links here.
        body = body.replace("https://colombod.github.io/dnd-companion/", "https://colombod.github.io/questwheel/")
        if excerpt:
            sections = re.findall(r"<!-- player-guide:start -->(.*?)<!-- player-guide:end -->", body, re.S)
            if not sections:
                raise ValueError(f"Missing player guide sections in {source}")
            body = "\n\n".join(sections)
        if filename == "features.html" and tag == latest_tag:
            highlight = release_highlight(body, version)
        refs = set(ASSET.findall(body))
        for asset in refs:
            data = content("docs/" + asset, revision)
            if asset in assets and assets[asset] != data:
                raise ValueError(f"Conflicting versions of {asset} in guide {version}")
            assets[asset] = data
        sample = "tools/test_support/local-characters/martial.json"
        if f'href="../{sample}"' in body:
            assets["ember-vale.questwheel.json"] = content(sample, revision)
            body = body.replace(f'href="../{sample}"', 'href="ember-vale.questwheel.json"')
        pages[filename] = (title, body)
    for asset, data in assets.items():
        dest = directory / asset
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    nav = ('<a href="install.html">Updates &amp; recovery</a><a href="index.html">Manual</a>'
           '<a href="features.html">Features</a><a href="rules.html">Rules</a>'
           )
    for filename, (title, text) in pages.items():
        text = text.replace("](../usb/setup.html)", "](../../usb/setup.html)")
        for source, target, _, _ in guides:
            text = text.replace("](" + Path(source).name, "](" + target)
        html = subprocess.check_output(["pandoc", "-f", "gfm", "-t", "html5", "--wrap=none",
                                        "--toc", "--toc-depth=3", "--template", str(GUIDE / "article.html")],
                                       input=text, text=True)
        heading = re.search(r"<h1\b[^>]*>.*?</h1>", html, re.DOTALL)
        if not heading:
            raise ValueError(f"Missing player-facing title in {filename}")
        chapter_image = {"index.html": "skills.png", "features.html": "spellbook.png",
                         "rules.html": "saves.png"}.get(filename)
        illustration = "../../usb/dial-end.svg"
        if chapter_image and "screens/guide/" + chapter_image in assets:
            illustration = "screens/guide/" + chapter_image
        chapter = (f'<header class="chapter"><div><p>{escape(label)}</p>{heading.group()}</div>'
                   f'<img src="{illustration}" width="112" height="112" alt=""></header>')
        html = chapter + html[:heading.start()] + html[heading.end():]
        if filename == "index.html" and latest_tag == tag == "v0.1.12" and (ROOT / "firmware/VERSION").read_text().strip() == "0.1.13":
            preview_link = '<p><a href="../../preview/v0.1.13/index.html#gesture-reference">Testing 0.1.13? Preview the new touch gestures</a></p>'
            html = html.replace('<h2 id="gesture-reference">Gesture reference</h2>',
                                '<h2 id="gesture-reference">Gesture reference</h2>' + preview_link)
        if filename == "index.html" and not tag and version == "0.1.13" and latest_tag:
            html = html.replace('<h2 id="gesture-reference">Gesture reference</h2>',
                                '<h2 id="gesture-reference">Gesture reference</h2>'
                                '<p>These gestures apply to the development build with upward-swipe navigation. '
                                f'For build <code>ed128e86f</code>, use the <a href="../../guide/{latest_tag}/index.html#gesture-reference">earlier controls</a>.</p>')
        if filename == "install.html" and tag and tag == latest_tag:
            html = '<p class="archive-notice"><a href="../../usb/index.html">First install? Identify the dial and install in your browser.</a></p>' + html
        if tag and latest_tag and tag != latest_tag:
            html = (f'<p class="archive-notice">Archived guide for firmware {version}. '
                    f'<a href="../{latest_tag}/{filename}">See the current guide</a>.</p>' + html)
        page(directory / filename, "../../", f"{title} · {label}", html,
             nav.replace(f'href="{filename}"', f'href="{filename}" aria-current="page"'))
    return path, label, highlight


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--preview", action="store_true", help="Read working-tree docs into a private local preview")
    modes.add_argument("--published", action="store_true", help="Read stable GitHub releases and their local tags")
    args = parser.parse_args()
    factory_release = latest_release()
    tags = [None] if args.preview else released_tags()
    if args.published:
        current_tag = factory_release["tag_name"]
        tags.remove(current_tag)
        tags.insert(0, current_tag)
    BUILD.mkdir(exist_ok=True)
    dest = BUILD / ("player-guide-preview" if args.preview else "player-guide")
    with TemporaryDirectory(dir=BUILD) as temp:
        output = Path(temp) / "site"
        output.mkdir()
        build_usb_checker(output / "usb", factory_release)
        guides = [render_version(output, tag, tags[0]) for tag in tags]
        if tags[0] == "v0.1.12" and (ROOT / "firmware/VERSION").read_text().strip() == "0.1.13":
            render_version(output, None, tags[0])
        elif "v0.1.13" in tags:
            dest_manual = "../../guide/v0.1.13/index.html#gesture-reference"
            archived_preview = output / "preview/v0.1.13/index.html"
            archived_preview.parent.mkdir(parents=True, exist_ok=True)
            page(archived_preview, "../../", "Touch gestures · 0.1.13",
                 f'<h1 id="gesture-reference">Touch gestures</h1><p><a href="{dest_manual}">Read the released 0.1.13 gesture guide</a>.</p>', "")
        first, label, highlight = guides[0]
        shutil.copyfile(GUIDE / "guide-hero.webp", output / "guide-hero.webp")
        shutil.copytree(GUIDE / "fonts", output / "fonts")
        shutil.copytree(GUIDE / "films", output / "films")
        (output / "guide.css").write_bytes((GUIDE / "guide.css").read_bytes())
        latest = f"refs/tags/{tags[0]}" if tags[0] else None
        (output / "dragon-eye.jpg").write_bytes(content("docs/screens/art/dragon-eye.jpg", latest))
        links = "".join(f'<li><a href="{url}/index.html">{name}</a></li>' for url, name, _ in guides[1:])
        archive = (f'<details><summary>Earlier firmware guides</summary><ul class="version-list">{links}</ul></details>'
                   if links else "")
        manual = (output / first / "index.html").read_text()
        if 'id="create-a-local-character"' in manual:
            intro = "Create a character from your sheet, import a character file, or use a public D&D Beyond link. You can set up a local character over USB with Wi-Fi off."
        else:
            intro = "To import from D&D Beyond, connect the dial to Wi-Fi and paste the character’s public share link into setup. Once saved, the character plays offline."
        home = Template((GUIDE / "home.html").read_text()).substitute(
            first=first, label=label,
            setup_intro=escape(intro),
            usb_setup_link=('<a href="usb/setup.html">Configure over USB</a>'
                            if 'id="set-up-from-a-computer-over-usb"' in manual else ""),
            version=Path(first).name.removeprefix("v"), highlight=escape(highlight), archive=archive)
        page(output / "index.html", "", "Player guide", home,
             '<a href="#setup">Setup</a><a href="#at-the-table">Play</a><a href="#hardware">Hardware</a>')
        (output / ".nojekyll").touch()
        check_links(output)
        if dest.exists():
            shutil.rmtree(dest)
        output.rename(dest)
    print(f"Built {len(guides)} firmware guide(s) in {dest}")


if __name__ == "__main__":
    main()
