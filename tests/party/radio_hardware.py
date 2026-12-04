"""Mac hardware scenarios. Invocations and preconditions are in README.md."""
import argparse
import array
import asyncio
import fcntl
import json
import os
from pathlib import Path
import re
import select
import subprocess
import sys
import termios
import time
import tty

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"tools/party_peer"))
from private_save import ACK, FETCH, LEAVE, PUBLIC, REQUEST, Ledger, exchange
from puck_player import authenticate, enroll


class Dial:
    def __init__(self,port):
        self.fd=os.open(port,os.O_RDWR|os.O_NOCTTY|os.O_NONBLOCK)
        tty.setraw(self.fd)
        fcntl.ioctl(self.fd,termios.TIOCMBIS,array.array("i",[termios.TIOCM_DTR]))
        time.sleep(.5)

    def command(self,line):
        os.write(self.fd,(line+"\n").encode())
        time.sleep(.5)
        data=bytearray()
        while select.select([self.fd],[],[],.2)[0]:data.extend(os.read(self.fd,8192))
        return data.decode(errors="replace")

    def wait(self,pattern,seconds=25):
        deadline=time.monotonic()+seconds
        while time.monotonic()<deadline:
            report=self.command("STATUS")
            if re.search(pattern,report):return report
        raise AssertionError(f"Missing {pattern} in {report}")

    def tap(self,x,y):self.command(f"GESTURE {x} {y} 0 0")

    def open_party(self,character):
        self.command(f"OPEN {character}")
        if "dimmed=1" in self.command("STATUS"):self.tap(180,45)
        self.command("TURN -1")
        self.tap(55,173)
        self.wait(r"STATE page=13 ")


def associate(args,ticket):
    subprocess.run([str(args.associate.resolve())],input=json.dumps(ticket).encode(),check=True,timeout=40)
    for _ in range(30):
        try:
            authenticate(ticket)
            return
        except OSError:time.sleep(.5)
    raise RuntimeError("No authenticated reply over the puck network")


async def approve_dm(args,dial):
    task=asyncio.create_task(enroll(args))
    try:
        await asyncio.to_thread(dial.wait,r"PARTY stage=15 ",55)
        await asyncio.to_thread(dial.tap,180,224)
        return await task
    finally:
        if not task.done():task.cancel()


def scenario(args):
    os.umask(0o077)
    args.out.mkdir(parents=True,exist_ok=True)
    evidence=args.out/"scenario.jsonl"
    if evidence.exists():raise ValueError("Choose a fresh private evidence directory")
    def record(step,**fields):
        with evidence.open("a") as f:f.write(json.dumps(dict(step=step,**fields))+"\n")
        print(step,flush=True)
    dial=Dial(args.port)
    ember=json.loads(args.leaving_ticket.read_text())
    original_ip=subprocess.check_output(["ipconfig","getifaddr",args.interface],text=True).strip()
    preferred=subprocess.check_output(["networksetup","-listpreferredwirelessnetworks",args.interface],text=True)
    was_preferred=ember["ssid"] in [line.strip() for line in preferred.splitlines()[1:]]
    trace=[]
    try:
        report=dial.wait(r"HOST active=1 .*mode=2")
        assert f"active={args.founder_name} " in report and "TABLE players=1 " in report
        associate(args,ember)
        exchange(ember,LEAVE,0,trace)
        dial.wait("TABLE players=0 ")
        record("Given the previous player explicitly left, only the founder can vote")
        dial.open_party(args.character)
        dial.tap(180,266)
        args.ticket=args.out/"dm-ticket.json"
        args.dm=True
        mira=asyncio.run(approve_dm(args,dial))
        associate(args,mira)
        record("When the founder approves the named DM on the puck")
        dial.command("GESTURE 180 180 0 -80")
        dial.wait("STATE page=2 ")
        ledger_path=args.out/"ruling.sqlite3"
        ledger=Ledger(ledger_path)
        req=1
        ident=ledger.prepare(mira,req,args.dc,args.adjustment)
        assert exchange(mira,REQUEST,req,trace)==(1,0,0)
        dial.wait("request=1 save=1")
        if "dimmed=1" in dial.command("STATUS"):dial.tap(180,45)
        dial.command("TURN 1")
        dial.wait("request=1 save=2")
        # The DM does not fetch until after the physical association drops.
        assert ledger.db.execute("SELECT count(*) FROM saves WHERE die IS NOT NULL").fetchone()==(0,)
        ledger.db.close()
        record("And the founder rolls before any reply has been collected")
        subprocess.run(["networksetup","-setairportpower",args.interface,"off"],check=True)
        dial.wait("HOST active=1 stations=0")
        record("And the host observes the Mac Wi-Fi station disconnect")
        subprocess.run(["networksetup","-setairportpower",args.interface,"on"],check=True)
        associate(args,mira)
        report=dial.wait("HOST active=1 stations=1")
        assert "request=1 save=2" in report
        record("Then the same DM authenticates to the private AP with the pending roll")
        first=exchange(mira,FETCH,req,trace)
        ledger=Ledger(ledger_path)
        fresh,total,dc=ledger.receive(ident,first)
        assert fresh and total==first[1]+first[2]+args.adjustment and dc==args.dc
        ledger.db.close()  # restart between receipt and acknowledgement
        again=exchange(mira,FETCH,req,trace)
        ledger=Ledger(ledger_path)
        assert again==first and ledger.receive(ident,again)==(False,total,dc)
        assert exchange(mira,ACK,req,trace)==exchange(mira,ACK,req,trace)==(3,first[1],first[2])
        assert ledger.db.execute("SELECT count(*) FROM saves WHERE die IS NOT NULL").fetchone()==(1,)
        ledger.db.close()
        dial.wait("request=1 save=3")
        record("And two deliveries and two acknowledgements commit one result",die=first[1],sheetBonus=first[2],dmTotal=total)
        for sent,received in trace:
            request=PUBLIC.unpack(bytes.fromhex(sent))
            reply=PUBLIC.unpack(bytes.fromhex(received))
            assert request[5:]==(0,0,0,0) and request[1:5]==reply[1:5] and reply[0]==request[0]|128
            assert reply[5:] in [(0,0,0,0),(1,0,0,0),(*first,0),(3,first[1],first[2],0)]
        record("And the authenticated public messages contain only public fields",publicBodies=trace)
    finally:
        os.close(dial.fd)
        subprocess.run(["networksetup","-setairportpower",args.interface,"on"],check=True)
        if not was_preferred:
            subprocess.run(["networksetup","-removepreferredwirelessnetwork",args.interface,ember["ssid"]],capture_output=True)
        for attempt in range(3):
            subprocess.run(["networksetup","-setairportnetwork",args.interface,args.restore_network],capture_output=True,timeout=45)
            for _ in range(10):
                current=subprocess.run(["ipconfig","getifaddr",args.interface],capture_output=True,text=True)
                if current.stdout.strip()==original_ip:break
                time.sleep(1)
            else:continue
            break
        else:raise RuntimeError("Could not verify original Wi-Fi address after cleanup")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("port","interface","restore-network","founder-name","party","name"):p.add_argument("--"+name,required=True)
    for name in ("out","leaving-ticket","associate"):p.add_argument("--"+name,type=Path,required=True)
    p.add_argument("--character",type=int,required=True)
    p.add_argument("--dc",type=int,default=15)
    p.add_argument("--adjustment",type=int,default=-4)
    scenario(p.parse_args())
