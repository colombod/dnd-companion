"""Seven-voter Lanterns acceptance on a founder puck with six Mac player processes."""
import argparse
import asyncio
import json
import multiprocessing
import os
import secrets
from pathlib import Path
import subprocess
import time
from types import SimpleNamespace

from radio_hardware import Dial, associate
from dm_vote import inspect, vote
from private_save import exchange, LEAVE, REQUEST
from puck_player import authenticate, enroll, store

GUESTS=("Ember","Vesper","Rowan","Ash","Lark","Briar")


def player(path,pipe):
    ticket=json.loads(path.read_text())
    try:
        authenticate(ticket)
        pipe.send(ticket["player"])
        while True:
            action,proposal=pipe.recv()
            if action=="inspect":pipe.send(inspect(ticket))
            elif action=="approve":pipe.send(vote(ticket,proposal,True))
            elif action=="stop":return
            else:raise ValueError(action)
    finally:
        pipe.close()


class Seat:
    def __init__(self,path):
        ctx=multiprocessing.get_context("spawn")
        self.pipe,child=ctx.Pipe()
        self.process=ctx.Process(target=player,args=(path,child),daemon=True)
        self.process.start()
        child.close()
        self.identity=self.read()

    def read(self):
        if not self.pipe.poll(10):raise TimeoutError("Player did not answer")
        return self.pipe.recv()

    def call(self,action,proposal=0):
        self.pipe.send((action,proposal))
        return self.read()

    def close(self):
        self.process.terminate()
        self.process.join(5)
        assert not self.process.is_alive()
        self.pipe.close()


async def run(args):
    os.umask(0o077)
    args.out.mkdir(parents=True,exist_ok=False)
    guests={}
    dial=Dial(args.port)
    original=subprocess.check_output(["ipconfig","getifaddr",args.interface],text=True).strip()
    ember=json.loads(args.ember.read_text())
    known=subprocess.check_output(["networksetup","-listpreferredwirelessnetworks",args.interface],text=True)
    candidate=None
    def record(step,**fields):
        print(step,fields,flush=True)
        with (args.out/"events.jsonl").open("a") as f:f.write(json.dumps(dict(step=step,**fields))+"\n")
    async def invite(name,path,dm):
        task=asyncio.create_task(enroll(SimpleNamespace(party=args.party,name=name,ticket=path,dm=dm)))
        try:
            await asyncio.to_thread(dial.wait,"PARTY stage=15 ",55)
            await asyncio.to_thread(dial.tap,180,224)
            return task
        except BaseException:
            task.cancel()
            raise
    try:
        status=dial.command("STATUS")
        initial_count=6 if args.saved_roster else 1
        assert f"TABLE players={initial_count} " in status and f"active={args.founder} " in status
        await asyncio.to_thread(associate,args,ember)
        prior_dm=json.loads(args.previous_dm.read_text())
        exchange(prior_dm,LEAVE,0)
        guests["Ember"]=Seat(args.ember)
        dial.open_party(args.character)
        dial.tap(180,266)
        for count,name in enumerate(GUESTS[1:],2):
            if args.saved_roster:
                guests[name]=Seat(args.saved_roster/(name+".json"))
                continue
            path=args.out/(name+".json")
            await (await invite(name,path,False))
            guests[name]=Seat(path)
            dial.wait(f"TABLE players={count} ")
            dial.wait("PARTY stage=0 ")
            dial.tap(180,224)
        assert len({s.identity for s in guests.values()})==6
        record("Six separate guest identities authenticated before the DM requested admission")
        path=args.out/"Mira.json"
        store(path,dict(group=prior_dm["group"],player=prior_dm["player"],key=secrets.token_hex(32)))
        candidate=await invite("Mira",path,True)
        await asyncio.to_thread(dial.wait,"PARTY stage=17 ")
        proposal,name,state,yes,total=guests["Ember"].call("inspect")
        assert name=="Mira" and (state,yes,total)==(1,1,7)
        record("Founder approved",proposal=proposal,yes=yes,total=total)
        identity=guests["Ember"].identity
        guests.pop("Ember").close()
        for expected,name in enumerate(GUESTS[1:],2):
            assert guests[name].call("inspect")== (proposal,"Mira",1,expected-1,7)
            assert guests[name].call("approve",proposal)==(1,expected,7)
            assert guests[name].call("approve",proposal)==(1,expected,7)
            record("Distinct approval with duplicate replay",player=name,yes=expected,total=7)
            await asyncio.sleep(.1)
        report=dial.wait(f"VOTE proposal={proposal} state=1 yes=6 eligible=7")
        assert "TABLE players=6 " in report and not candidate.done()
        pending=json.loads(path.read_text())
        assert "password" not in pending
        try:exchange(pending,REQUEST,1)
        except TimeoutError:pass
        else:raise AssertionError("DM authority before final vote")
        record("DM request denied with one absent voter")
        guests["Ember"]=Seat(args.ember)
        assert guests["Ember"].identity==identity
        assert guests["Ember"].call("inspect")==(proposal,"Mira",1,6,7)
        assert guests["Ember"].call("approve",proposal)==(3,7,7)
        assert guests["Ember"].call("approve",proposal)==(3,7,7)
        mira=await candidate
        authenticate(mira)
        final=dial.wait(f"VOTE proposal={proposal} state=3 yes=7 eligible=7")
        assert "TABLE players=6 " in final
        record("Returning seat unlocked DM admission exactly once",yes=7,total=7)
        dial.command("GESTURE 180 180 0 -80")
        dial.wait(f"STATE page=2 candidate={args.founder} active={args.founder} ")
    finally:
        if candidate and not candidate.done():candidate.cancel()
        for guest in guests.values():guest.close()
        os.close(dial.fd)
        if ember["ssid"] not in [s.strip() for s in known.splitlines()[1:]]:
            subprocess.run(["networksetup","-removepreferredwirelessnetwork",args.interface,ember["ssid"]],capture_output=True)
        for _ in range(3):
            subprocess.run(["networksetup","-setairportnetwork",args.interface,args.restore_network],capture_output=True,timeout=45)
            for _ in range(10):
                ip=subprocess.run(["ipconfig","getifaddr",args.interface],capture_output=True,text=True)
                if ip.stdout.strip()==original:break
                time.sleep(1)
            else:continue
            break
        else:raise RuntimeError("Mac Wi-Fi restoration unverified")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("port","party","founder","interface","restore-network"):p.add_argument("--"+key,required=True)
    for key in ("out","ember","previous-dm","associate"):p.add_argument("--"+key,type=Path,required=True)
    p.add_argument("--saved-roster",type=Path,help="Reopen six existing guest seats after a firmware update")
    p.add_argument("--character",type=int,required=True)
    asyncio.run(run(p.parse_args()))
