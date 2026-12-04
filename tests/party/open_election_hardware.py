"""Open election, missing roll and late reconciliation on the existing venue LAN.

No host radio configuration or network association commands are used.
"""
import argparse
import json
import multiprocessing
import os
from pathlib import Path
import re
import secrets
import sqlite3
import struct
import subprocess
import time

from radio_hardware import Dial
from open_election import discover, dm_operation, replicate, play_action
from private_save import Ledger
from succession import SNAP, puck, run_server, vote_after_loss
from takeover_hardware import NAMES


def venue(dial):
    dial.command("PARTY VENUE")
    report=dial.wait(r"PARTYLINK venue=1 station=(?!0\.0\.0\.0)[0-9.]+",60)
    return re.search(r"PARTYLINK venue=1 station=([0-9.]+)",report)[1],45871


def main(args):
    os.umask(0o077)
    args.out.mkdir(mode=0o700,exist_ok=args.resume)
    credentials=dict(zip(NAMES,args.seats,strict=True))
    seats={n:json.loads(p.read_text()) for n,p in credentials.items()}
    mira=seats["Mira"]
    dial=Dial(args.port)
    rom=[args.esptool,"--chip","esp32s3","--port",args.port,"--no-stub"]
    held=False
    services=[]
    def log(msg):
        print(msg,flush=True)
        with (args.out/"results.txt").open("a") as out: print(msg,file=out)
    try:
        status=dial.wait("build="+re.escape(args.build))
        assert "active=Orphen " in status and "HOST active=1" in status
        old=venue(dial)
        if args.resume:
            if list(args.out.glob("*.sqlite")):raise ValueError("An election store already exists")
            req=int(re.search(r"TABLE players=6 request=(\d+) save=2",status)[1])
            portfolios={name:next((args.out/name).iterdir()) for name in NAMES}
            for name,term in portfolios.items():
                seat=seats[name]["player"]
                copy=(term/f"{seat}.checkpoint").read_bytes()
                assert puck(seats[name],6,struct.pack("!I",seat),old)==copy and SNAP.unpack(copy[:SNAP.size])[3]==req
        else:
            req=1+int(re.search(r"TABLE players=6 request=(\d+) save=(?:0|3)\b",status)[1])
            puck(mira,5,struct.pack("!4I",0,4,args.founder,req),old)
            from private_save import PUBLIC, REQUEST
            import hmac,socket
            challenge=secrets.token_bytes(8)
            body=PUBLIC.pack(REQUEST,bytes.fromhex(mira["group"]),mira["player"],challenge,req,0,0,0,0)
            key=bytes.fromhex(mira["key"])
            with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
                sock.settimeout(3);sock.connect(old);sock.send(body+hmac.digest(key,body,"sha256"));reply=sock.recv(256)
                assert hmac.compare_digest(reply[-32:],hmac.digest(key,reply[:-32],"sha256"))
                assert PUBLIC.unpack(reply[:-32])[5:]==(1,0,0,0)
            portfolios={n:replicate(t,args.out/n,old) for n,t in seats.items()}
            log("Seven seats cached all eligible candidates before Orphen rolled. No host was nominated.")
            if "dimmed=1" in dial.command("STATUS"):dial.tap(180,45)
            dial.command("TURN 1");dial.wait(f"request={req} save=2")
        os.close(dial.fd);dial=None;held=True
        result=subprocess.check_output(rom+["--after","no-reset","flash-id"],text=True)
        assert args.mac.lower() in result.lower()
        ctx=multiprocessing.get_context("spawn")
        addresses=[]
        # Only after host loss do available members stand. Ember is absent.
        for name in ("Vesper","Rowan"):
            seat=seats[name]["player"];term=portfolios[name]
            reader,writer=ctx.Pipe(False)
            proc=ctx.Process(target=run_server,args=(args.out/f"{name}.sqlite",term/f"{seat}.checkpoint",seat,
                ("127.0.0.1",0),writer,credentials[name],old,term/f"{seat}.wrapped"),daemon=True)
            proc.start();services.append(proc)
            assert reader.poll(8)
            addresses.append(reader.recv())
        candidate,addr=discover(portfolios["Mira"],addresses,.05)
        winner=next(n for n,t in seats.items() if t["player"]==candidate)
        assert winner in ("Vesper","Rowan") and candidate==min(seats[n]["player"] for n in ("Vesper","Rowan"))
        def checkpoint(name):return (portfolios[name]/f"{candidate}.checkpoint").read_bytes()
        def view():
            return struct.unpack("!IIBb",dm_operation(mira,checkpoint("Mira"),addr,b"view",secrets.token_bytes(8)))
        for count,name in enumerate(("Vesper","Rowan","Ash","Lark","Briar"),1):
            electorate=portfolios[name]/"seat.sqlite"
            assert vote_after_loss(seats[name],checkpoint(name),electorate,addr,old)==count
            assert vote_after_loss(seats[name],checkpoint(name),electorate,addr,old)==count
            if count==4:
                try:view()
                except TimeoutError:pass
                else:raise AssertionError("Minority served turn")
        assert view()==(4,args.founder,0,0)
        nxt=seats["Ash"]["player"]
        for _ in range(2):dm_operation(mira,checkpoint("Mira"),addr,b"turn",struct.pack("!II",4,nxt))
        assert view()==(5,nxt,0,0)
        frame=checkpoint("Mira")[:SNAP.size]
        roll=secrets.randbelow(20)+1
        for _ in range(2):
            play_action(mira,frame,addr,5,req+1,nxt)
            play_action(seats["Ash"],frame,addr,5,req+1,nxt,(roll,1))
        assert view()==(5,nxt,0,0)
        log(f"Ash rolled {roll}+1 on request {req+1} while the original puck was offline.")
        log(f"{winner} won after five votes without Ember. Mira advanced to Ash on turn 5; Orphen's save remained pending.")
        subprocess.run(rom+["--after","hard-reset","flash-id"],check=True,capture_output=True)
        held=False;time.sleep(4);dial=Dial(args.port)
        dial.wait(r"PARTYLINK venue=1 station=(?!0\.0\.0\.0)[0-9.]+",90)
        state=dial.wait(f"request={req} save=3",45)
        state=dial.wait(r"PARTYLINK venue=1 station=[0-9.]+ mode=1",25)
        assert f"SUCCESSION follower=1 leader={candidate} turn=5 actor={nxt}" in state
        assert "HOST active=0" in state and "active=Orphen count=3" in state
        turn,actor,die,bonus=view()
        assert (turn,actor)==(5,nxt) and 1<=die<=20
        ledger=Ledger(args.out/"mira.sqlite")
        ident=ledger.prepare(mira,req,15,-4)
        assert ledger.receive(ident,(2,die,bonus))[0]
        assert not ledger.receive(ident,(2,*view()[2:]))[0]
        ledger.db.close()
        with sqlite3.connect(args.out/f"{winner}.sqlite") as db:
            assert db.execute("SELECT request,die,bonus FROM rolls ORDER BY request").fetchall()==[(req,die,bonus),(req+1,roll,1)]
        log(f"Original puck returned in station-only mode. Late save {die}+{bonus} counted once on its original request; turn 5 stayed with Ash.")
    finally:
        for proc in services:proc.terminate();proc.join(5)
        if held:subprocess.run(rom+["--after","hard-reset","flash-id"],capture_output=True)
        if dial:os.close(dial.fd)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("port","build","mac"):p.add_argument("--"+key,required=True)
    for key in ("esptool","out"):p.add_argument("--"+key,type=Path,required=True)
    p.add_argument("--founder",type=int,required=True)
    p.add_argument("--resume",action="store_true",help="Resume the same pre-election outage fixture after verifying the cached epoch")
    p.add_argument("--seats",nargs=7,type=Path,required=True)
    main(p.parse_args())
