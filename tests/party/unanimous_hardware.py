"""Exercise two authenticated player seats and a DM candidate using one dial and a Mac."""
import argparse
import asyncio
from contextlib import suppress
import json
import os
from pathlib import Path
import subprocess
import time
from types import SimpleNamespace

from radio_hardware import Dial, associate
from dm_vote import inspect, vote
from private_save import LEAVE, REQUEST, exchange
from puck_player import enroll, store


async def run(a):
    os.umask(0o077)
    a.out.mkdir(parents=True,exist_ok=False)
    dial=Dial(a.port)
    ember=json.loads(a.player_ticket.read_text())
    original_ip=subprocess.check_output(["ipconfig","getifaddr",a.interface],text=True).strip()
    preferred=subprocess.check_output(["networksetup","-listpreferredwirelessnetworks",a.interface],text=True)
    was_preferred=ember["ssid"] in [v.strip() for v in preferred.splitlines()[1:]]
    async def wait(pattern):return await asyncio.to_thread(dial.wait,pattern,55)
    async def tap(x,y):await asyncio.to_thread(dial.tap,x,y)
    def record(step,**fields):
        print(step,fields,flush=True)
        with (a.out/"steps.jsonl").open("a") as f:f.write(json.dumps(dict(step=step,**fields))+"\n")
    def invitation(name,ticket,dm):
        return asyncio.create_task(enroll(SimpleNamespace(party=a.party,name=name,ticket=ticket,dm=dm)))
    candidate=None
    try:
        # A prior DM can explicitly leave before this scenario. Re-enroll the
        # original player's stable identity if the previous fixture had them leave.
        if a.prior_dm:
            old=json.loads(a.prior_dm.read_text())
            await asyncio.to_thread(associate,a,old)
            exchange(old,LEAVE,0)
        dial.open_party(a.character)
        await tap(180,266)
        status=dial.command("STATUS")
        if "TABLE players=0 " in status:
            path=a.out/"player.json"
            store(path,{k:ember[k] for k in ("player","key","group")})
            candidate=invitation(a.player,path,False)
            await wait("PARTY stage=15 ")
            await tap(180,224)
            ember=await candidate
            await wait("PARTY stage=0 ")
            await tap(180,224)
        await asyncio.to_thread(associate,a,ember)
        await wait("TABLE players=1 ")
        record("Given the same guest player is enrolled and present")
        previous=0
        for decline in (True,False):
            path=a.out/"dm.json"
            candidate=invitation(a.dm,path,True)
            await wait("PARTY stage=15 ")
            await tap(180,224)
            await wait("PARTY stage=17 ")
            proposal,name,state,yes,total=inspect(ember)
            assert name==a.dm and (state,yes,total)==(1,1,2) and proposal>previous
            await tap(180,224)
            assert inspect(ember)==(proposal,name,1,1,2)
            assert not candidate.done()
            pending=json.loads(path.read_text())
            assert "password" not in pending
            try:exchange(pending,REQUEST,1)
            except TimeoutError:pass
            else:raise AssertionError("Candidate acquired DM privileges before unanimity")
            record("Founder approval alone keeps the DM waiting",proposal=proposal,approvals=yes,eligible=total)
            if decline:
                assert vote(ember,proposal,False)==(2,1,2)
                try:await candidate
                except PermissionError:pass
                else:raise AssertionError("Declined candidate received access")
                assert vote(ember,proposal,True)==(2,1,2)
                record("A decline terminates this proposal even after a late approval")
                previous=proposal
                await wait("PARTY stage=0 ")
                await tap(180,224)
                continue
            subprocess.run(["networksetup","-setairportpower",a.interface,"off"],check=True)
            await wait("HOST active=1 stations=0")
            await wait(f"VOTE proposal={proposal} state=1 yes=1 eligible=2")
            assert not candidate.done()
            subprocess.run(["networksetup","-setairportpower",a.interface,"on"],check=True)
            await asyncio.to_thread(associate,a,ember)
            assert inspect(ember)==(proposal,name,1,1,2)
            try:vote(ember,previous,True)
            except TimeoutError:pass
            else:raise AssertionError("Old proposal vote was accepted")
            record("Disconnect and authenticated rejoin preserve both electorate and pending vote")
            assert vote(ember,proposal,True)==vote(ember,proposal,True)==(3,2,2)
            mira=await candidate
            await asyncio.to_thread(associate,a,mira)
            await wait(f"VOTE proposal={proposal} state=3 yes=2 eligible=2")
            await wait("TABLE players=1 ")
            record("The second distinct approval grants the DM seat exactly once")
        dial.command("GESTURE 180 180 0 -80")
        await wait("STATE page=2 ")
    finally:
        if candidate and not candidate.done():
            candidate.cancel()
            with suppress(asyncio.CancelledError):await candidate
        os.close(dial.fd)
        subprocess.run(["networksetup","-setairportpower",a.interface,"on"],check=True)
        if not was_preferred:
            subprocess.run(["networksetup","-removepreferredwirelessnetwork",a.interface,ember["ssid"]],capture_output=True)
        for _ in range(3):
            subprocess.run(["networksetup","-setairportnetwork",a.interface,a.restore_network],capture_output=True,timeout=45)
            for _ in range(10):
                ip=subprocess.run(["ipconfig","getifaddr",a.interface],capture_output=True,text=True).stdout.strip()
                if ip==original_ip:break
                time.sleep(1)
            else:continue
            break
        else:raise RuntimeError("Original Wi-Fi address not restored")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("port","party","dm","player","interface","restore-network"):p.add_argument("--"+key,required=True)
    for key in ("out","player-ticket","associate"):p.add_argument("--"+key,type=Path,required=True)
    p.add_argument("--prior-dm",type=Path)
    p.add_argument("--character",type=int,required=True)
    asyncio.run(run(p.parse_args()))
