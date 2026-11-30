"""Convert a public D&D Beyond character or saved service JSON to a portable Questwheel character."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from urllib.parse import urlsplit

from seed_picker import ROOT, fetch

LIMIT = 4 * 1024 * 1024


def source(argument):
    url = urlsplit(argument)
    expected = None
    if url.scheme:
        match = re.fullmatch(r"/characters/([1-9][0-9]{0,9})(?:/[\w-]+)?/?", url.path)
        if url.scheme != "https" or url.netloc not in ("www.dndbeyond.com", "dndbeyond.com") or not match:
            raise ValueError("Use an individual public D&D Beyond character link or a saved JSON response.")
        expected = int(match[1])
        raw = fetch(f"https://character-service.dndbeyond.com/character/v5/character/{expected}", LIMIT)
    else:
        with Path(argument).open("rb") as stream:
            raw = stream.read(LIMIT + 1)
        if len(raw) > LIMIT:
            raise ValueError("The input exceeds 4 MiB.")
    payload = json.loads(raw)
    data = payload.get("data") if isinstance(payload, dict) else None
    ident = data.get("id") if isinstance(data, dict) else None
    if not isinstance(ident, int) or not 0 < ident < 2**32 or payload.get("success") is not True:
        raise ValueError("Expected a successful D&D Beyond character response.")
    if expected is not None and ident != expected:
        raise ValueError("The link and returned character IDs differ.")
    return ident, raw


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", help="public character link or saved character-service JSON")
    parser.add_argument("output", type=Path, help="new .questwheel.json file")
    parser.add_argument("--name", help="give the independent copy a new name")
    parser.add_argument("--headers", type=Path, default=ROOT / ".build/libraries/ArduinoJson/src",
                        help="ArduinoJson 7.4.2 src directory")
    args = parser.parse_args()
    try:
        if args.output.exists():
            raise ValueError(f"Choose a new output filename. {args.output} already exists.")
        if not (args.headers / "ArduinoJson.h").is_file():
            raise ValueError("Supply --headers pointing to ArduinoJson 7.4.2/src, or prepare the firmware build first.")
        ident, raw = source(args.source)
        with tempfile.TemporaryDirectory() as scratch:
            executable = Path(scratch) / "beyond-character"
            subprocess.run(["c++", "-std=c++17", "-I", str(ROOT / "tools/test_support"), "-I", str(args.headers),
                            str(ROOT / "tools/beyond_character.cpp"), "-o", str(executable)], check=True)
            result = subprocess.run([str(executable), str(ident), args.name or ""], input=raw,
                                    stdout=subprocess.PIPE, check=True)
        fd = os.open(args.output, os.O_WRONLY | os.O_EXCL | os.O_CREAT, 0o600)
        with os.fdopen(fd, "wb") as out:
            out.write(result.stdout)
        print(f"Saved {args.output}")
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"{exc}\n")


if __name__ == "__main__":
    main()
