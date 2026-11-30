"""Exercise the public-sheet-to-portable converter using a synthetic character."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from test_support.martial.profiles import profile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--headers", default=".build/libraries/ArduinoJson/src")
args = parser.parse_args()
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    src, dst = root / "source.json", root / "copy.questwheel.json"
    data = json.loads(profile(2))
    data["data"]["actions"]["class"].append({
        "name": "Practice focus", "id": "61",
        "limitedUse": {"maxUses": 0, "statModifierUsesId": 2, "operator": 1},
    })
    src.write_text(json.dumps(data))
    call = [sys.executable, "tools/convert_beyond.py", str(src), str(dst),
            "--name", "Test alternate", "--headers", args.headers]
    subprocess.run(call, check=True)
    copy = json.loads(dst.read_bytes())
    assert copy["format"] == "questwheel.character" and copy["version"] == 1
    assert copy["name"] == "Test alternate" and copy["level"] == 5 and copy["maxHP"] == 45
    assert copy["scores"] == [10,18,14,10,16,12]
    assert any(a["name"] == "Quarterstaff" and a["toHit"] == 7 and a["damage"] == "1d6+4" for a in copy["attacks"])
    assert any(r["name"] == "Practice focus" and r["uses"] == 4 for r in copy["resources"])
    original = dst.read_bytes()
    assert subprocess.run(call, capture_output=True).returncode and dst.read_bytes() == original
    src.write_text('{"success":false}')
    bad = root / "invalid.json"
    call[3] = str(bad)
    assert subprocess.run(call, capture_output=True).returncode and not bad.exists()
print("Converted synthetic sheet and clone. Existing output and invalid-input checks passed.")
