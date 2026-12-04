"""Local party regression entry point. No physical radios or player data required."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[2]
SCENARIOS={
    "Discovery, named invites and confirmed party switching": ["check_party_name","check_party_invite","check_party_switch"],
    "Selected Bless recipients and a relaying host": ["check_party_flow","check_party_relay"],
    "Unanimous DM approval, initiative and private saves": ["check_party_dm_role","check_party_dm","check_party_dm_restart"],
    "Interrupted portrait and inventory transfers": ["check_party_portraits","check_party_transfer"],
    "Offline table reconciliation": ["check_party_table"],
}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lean",default=shutil.which("lean"),help="Lean 4.24.0 binary or elan-managed lean")
    args=parser.parse_args()
    if not args.lean:parser.error("Install the pinned Lean toolchain or supply --lean")
    lean=str(Path(shutil.which(args.lean) or args.lean).absolute())
    version=subprocess.check_output([lean,"--version"],cwd=ROOT/"rules",text=True)
    if "version 4.24.0" not in version:raise RuntimeError(version)
    for file in sorted({*ROOT.joinpath("rules").glob("Party*.lean"), ROOT/"rules/PrivateSave.lean"}):
        model=file.stem
        if re.search(r"^\s*axiom\b",file.read_text(),re.M):
            raise RuntimeError(f"Unchecked declaration in {model}")
        print("Proof:",model,flush=True)
        subprocess.run([lean,"-DwarningAsError=true",model+".lean"],cwd=ROOT/"rules",check=True)
    with tempfile.TemporaryDirectory() as work:
        binary=Path(work)/"ballot"
        subprocess.run(["c++","-std=c++17","tools/check_party_ballot.cpp","-o",binary],cwd=ROOT,check=True)
        subprocess.run([binary],cwd=ROOT,check=True)
        subprocess.run([lean,"-DwarningAsError=true","-o",Path(work)/"PartyConsensus.olean","PartyConsensus.lean"],cwd=ROOT/"rules",check=True)
        oracle=subprocess.check_output([lean,"--run",ROOT/"tests/party/BallotOracle.lean"],cwd=ROOT/"rules",env={**os.environ,"LEAN_PATH":work})
        firmware=subprocess.check_output([binary,"--cases"],cwd=ROOT)
        if not oracle or oracle!=firmware:raise AssertionError("Firmware quorum decisions diverge from the Lean model")
        print("Lean matched all",len(oracle.splitlines()),"production ballot decisions.",flush=True)
    for title,programs in SCENARIOS.items():
        print("Scenario:",title,flush=True)
        for program in programs:subprocess.run([sys.executable,ROOT/"tools"/(program+".py")],cwd=ROOT,check=True)
    subprocess.run([sys.executable,"-m","unittest","discover","-s","tools/party_peer"],cwd=ROOT,check=True)

if __name__=="__main__": main()
