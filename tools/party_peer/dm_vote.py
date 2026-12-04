"""Inspect a named DM proposal and cast the current player's own authenticated vote."""
import argparse
import json
from pathlib import Path
from private_save import signed_reply

STATES=("no proposal","waiting","declined","admitted")


def inspect(ticket):
    _,body=signed_reply(ticket,7,0)
    proposal=int.from_bytes(body[21:25],"big")
    state,approvals,eligible=body[25:28]
    name=b""
    if proposal and state:
        for op in range(10,14):
            _,part=signed_reply(ticket,op,proposal)
            name+=part[25:29]
    return proposal,name.partition(bytes(1))[0].decode("ascii"),state,approvals,eligible


def vote(ticket,proposal,approve):
    _,body=signed_reply(ticket,8 if approve else 9,proposal)
    return tuple(body[25:28])


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--ticket",type=Path,required=True)
    p.add_argument("--proposal",type=int,help="Proposal number shown for this candidate")
    p.add_argument("choice",choices=["status","approve","decline"],default="status",nargs="?")
    a=p.parse_args()
    ticket=json.loads(a.ticket.read_text())
    proposal,name,state,yes,total=inspect(ticket)
    if a.choice!="status":
        if not proposal or proposal!=a.proposal:p.error("Inspect the current candidate and pass its proposal number")
        state,yes,total=vote(ticket,proposal,a.choice=="approve")
    print(f"{name} · proposal {proposal} · {STATES[state]} · {yes} of {total} approved")
