"""Run the production combat transactions against Lean and four synthetic character imports."""
import argparse
import os
from pathlib import Path
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lean", default="lean", help="Lean 4.24.0 executable")
    args = parser.parse_args()
    profile = runpy.run_path(str(ROOT / "tools/test_support/martial/profiles.py"))["profile"]
    with tempfile.TemporaryDirectory() as temp:
        out = Path(temp)
        binary = out / "combat"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Itools/test_support",
                        "-I.build/libraries/ArduinoJson/src", "tools/check_combat.cpp",
                        "firmware/Companion/session_store.cpp", "-o", binary], cwd=ROOT, check=True)
        fixtures = []
        for i in range(4):
            path = out / f"profile-{i}.json"
            path.write_text(profile(i))
            fixtures.append(path)
        subprocess.run([binary, *fixtures], check=True)
        engine = subprocess.check_output([binary])
        spec = subprocess.check_output([args.lean, "--run", "rules/Combat.lean"], cwd=ROOT)
        if engine != spec:
            raise SystemExit("Combat transactions and Lean results differ")
        print(f"{len(spec.splitlines())} combat cases match the executable Lean specification.")


if __name__ == "__main__":
    main()
