set -eu
test "$(docker info --format '{{.OSType}}')" = linux
docker compose version
# Lima shares this directory from macOS. Create it as the checkout owner.
mkdir -p dist
docker compose run --rm verify
docker compose run --rm build
python3 - <<'PYTHON'
from pathlib import Path
app = Path("dist/Companion.ino.bin").read_bytes()
version = Path("firmware/VERSION").read_text().strip()
assert 208 <= len(app) <= 3 * 1024 * 1024
assert app[0] == 0xe9 and app[12:14] == bytes([9, 0])
assert f"DIAL/waveshare-esp32-s3-knob-touch-lcd-1.8/dev/{version}\0".encode() in app
PYTHON
