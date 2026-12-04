"""Replay both previously qualified radio admission and reboot scenarios on a disposable fixture."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import time

from radio_hardware import Dial, ROOT


def start(args,script,flags,log):
    return subprocess.Popen([sys.executable,"-u",ROOT/"tools/party_peer"/script,*flags],stdout=log,stderr=subprocess.STDOUT)


def reset(args,dial):
    os.close(dial.fd)
    result=subprocess.check_output([args.esptool,"--chip","esp32s3","--port",args.port,"--no-stub",
                                    "--after","hard-reset","read-mac"],text=True)
    if args.mac.lower() not in result.lower():raise ValueError("Unexpected dial identity")
    time.sleep(4)
    return Dial(args.port)


def stop(process):
    process.terminate()
    process.wait(timeout=10)


def run(args):
    os.umask(0o077)
    args.out.mkdir(parents=True,exist_ok=False)
    d=Dial(args.port)
    process=None
    try:
        d.open_party(args.character)
        if args.host=="mac":
            flags=["--party",args.party,"--host","Mac","--address",args.address,"--store",args.out/"roster.sqlite3"]
            with (args.out/"host.log").open("w") as log:
                process=start(args,"host.py",flags+["--admit",args.name],log)
                d.tap(180,89);d.wait("PARTY stage=9")
                d.tap(180,224);d.wait("PARTY stage=11");d.tap(180,224)
                d.wait("GUEST phase=2");d.wait("STATE page=2 ")
                stop(process);process=None
            with (args.out/"return.log").open("w") as log:
                process=start(args,"host.py",flags+["--saved-only"],log)
                d=reset(args,d)
                status=d.wait("GUEST phase=2",60)
                assert f"active={args.name} " in status and "links=0 connected=0" in status and "passkeys=0" in status
                assert "LAN authenticated" in (args.out/"return.log").read_text()
        else:
            d.tap(180,266);d.wait("HOST active=1")
            with (args.out/"player.log").open("w") as log:
                process=start(args,"puck_player.py",["--party",args.party,"--name",args.name,"--watch",
                    "--ticket",args.out/"player.json","--associate",args.associate],log)
                d.wait("PARTY stage=15",55);d.tap(180,224)
                d.wait(r"HOST active=1 stations=1 receipts=[1-9]\d* mode=2",75)
                d.command("GESTURE 180 180 0 -80");d.wait("STATE page=2 ")
                d=reset(args,d)
                status=d.wait(r"HOST active=1 stations=1 receipts=[1-9]\d* mode=2",90)
                assert "STATE page=2 " in status and "wifi=0" in status and "links=0 connected=0" in status and "passkeys=0" in status
        (args.out/"postboot.txt").write_text(status)
    finally:
        if process:stop(process)
        try:os.close(d.fd)
        except OSError:pass
        if args.host=="puck":
            subprocess.run(["networksetup","-setairportnetwork",args.interface,args.restore_network],check=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--host",choices=["mac","puck"],required=True)
    for name in ("port","party","name","mac","esptool"):p.add_argument("--"+name,required=True)
    p.add_argument("--character",type=int,required=True)
    p.add_argument("--out",type=Path,required=True)
    p.add_argument("--address")
    p.add_argument("--associate")
    p.add_argument("--interface")
    p.add_argument("--restore-network")
    a=p.parse_args()
    if a.host=="mac" and not a.address:p.error("--address is required for a Mac host")
    if a.host=="puck" and not all((a.associate,a.interface,a.restore_network)):
        p.error("A puck host requires --associate, --interface, and --restore-network")
    run(a)
