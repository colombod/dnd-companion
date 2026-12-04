"""Cache an open election while the party is together; choose among available seats after loss."""
import argparse
import json
import os
from pathlib import Path
import socket
import struct

from puck_player import ENDPOINT
from standby import save_checkpoint
from succession import SNAP, digest, puck, vote_after_loss


def replicate(ticket, directory, previous_host):
    own = ticket["player"]
    def get(candidate):
        return puck(ticket,6,struct.pack("!I",candidate),previous_host)
    first = get(own)
    fields = SNAP.unpack(first[:SNAP.size])
    if fields[0].hex()!=ticket["group"] or fields[8:10]!=(0,0):
        raise ValueError("Expected a pending roll from this party")
    term = directory / (fields[0]+fields[1]).hex()
    term.mkdir(parents=True,exist_ok=True)
    for candidate in fields[10:]:
        data = first if candidate==own else get(candidate)
        if len(data)!=SNAP.size+7*32 or data[:24]!=first[:24] or data[28:SNAP.size]!=first[28:SNAP.size]:
            raise ValueError("Roster changed during replication")
        save_checkpoint(term/f"{candidate}.checkpoint",data)
    save_checkpoint(term/f"{own}.wrapped",puck(ticket,8,endpoint=previous_host))
    for seat in fields[10:]:
        save_checkpoint(term/f"{own}.{seat}.wrapped",puck(ticket,10,struct.pack("!I",seat),previous_host))
    return term


def discover(term, addresses, timeout=.35):
    # A listing can influence which candidate is proposed, never grant the role.
    available = {}
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
        sock.settimeout(timeout)
        sock.setsockopt(socket.SOL_SOCKET,socket.SO_BROADCAST,1)
        for path in term.glob("*.checkpoint"):
            candidate = int(path.stem)
            frame = path.read_bytes()[:SNAP.size]
            expected = digest(frame)
            for addr in addresses:
                sock.sendto(b"seek"+expected,addr)
            while True:
                try:
                    reply,source = sock.recvfrom(128)
                except TimeoutError:
                    break
                if reply==b"here"+expected:
                    available[candidate]=source
                    break
    if not available:
        raise RuntimeError("No eligible successor reachable")
    elected = min(available)
    return elected, available[elected]


def dm_operation(ticket, checkpoint, endpoint, command, arguments):
    import hmac
    frame=checkpoint[:SNAP.size]
    key=hmac.digest(bytes.fromhex(ticket["key"]),b"QD02"+frame,"sha256")
    payload=command+arguments
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as conn:
        conn.settimeout(2)
        conn.connect(endpoint)
        conn.send(payload+hmac.digest(key,payload,"sha256"))
        response=conn.recv(128)
    expected=(b"done" if command==b"turn" else command)+arguments
    if not response.startswith(expected) or not hmac.compare_digest(response[-32:],hmac.digest(key,response[:-32],"sha256")):
        raise ValueError("Unauthenticated turn response")
    return response[len(expected):-32]

def play_action(ticket,frame,endpoint,turn,request,actor,roll=None):
    import hmac
    action=b"die2" if roll is not None else b"ask2"
    domain=b"QP02"+frame+struct.pack("!I",actor) if roll is not None else b"QD02"+frame
    key=hmac.digest(bytes.fromhex(ticket["key"]),domain,"sha256")
    payload=struct.pack("!4sIIIBb",action,turn,request,actor,*(roll or (0,0)))
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as conn:
        conn.settimeout(2)
        conn.connect(endpoint)
        conn.send(payload+hmac.digest(key,payload,"sha256"))
        receipt=conn.recv(128)
    if not hmac.compare_digest(receipt,payload+hmac.digest(key,b"ok"+payload,"sha256")):
        raise ValueError("No authenticated action receipt")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ticket",required=True,type=Path)
    parser.add_argument("--old-host",default=ENDPOINT[0])
    actions=parser.add_subparsers(dest="action",required=True)
    prepare=actions.add_parser("prepare")
    for name in ("turn","actor","request"):
        prepare.add_argument("--"+name,type=int,required=True)
    capture=actions.add_parser("replicate")
    capture.add_argument("directory",type=Path)
    vote=actions.add_parser("vote")
    vote.add_argument("term",type=Path)
    vote.add_argument("--discovery",default="255.255.255.255")
    for name in ("advance","ask","roll","status"):
        cmd=actions.add_parser(name)
        cmd.add_argument("--checkpoint",type=Path,required=True)
        cmd.add_argument("--leader",required=True)
        cmd.add_argument("--port",type=int,default=45872)
        if name!="status":
            cmd.add_argument("--turn",required=True,type=int)
            cmd.add_argument("--actor",required=True,type=int)
        if name in ("ask","roll"):
            cmd.add_argument("--request",required=True,type=int)
        if name=="roll":
            cmd.add_argument("--die",required=True,type=int,choices=range(1,21))
            cmd.add_argument("--bonus",default=0,type=int)
    args=parser.parse_args()
    os.umask(0o077)
    ticket=json.loads(args.ticket.read_text())
    old=(args.old_host,45871)
    if args.action=="prepare":
        puck(ticket,5,struct.pack("!4I",0,args.turn,args.actor,args.request),old)
    elif args.action=="replicate":
        print(replicate(ticket,args.directory,old))
    elif args.action=="vote":
        candidate,endpoint=discover(args.term,[(args.discovery,45872)])
        checkpoint=(args.term/f"{candidate}.checkpoint").read_bytes()
        print(vote_after_loss(ticket,checkpoint,args.term/f"{ticket['player']}.votes.sqlite",endpoint,old))


    else:
        checkpoint=args.checkpoint.read_bytes()
        endpoint=(args.leader,args.port)
        if args.action=="advance":
            dm_operation(ticket,checkpoint,endpoint,b"turn",struct.pack("!II",args.turn,args.actor))
        elif args.action=="status":
            n,actor,die,bonus=struct.unpack("!IIBb",dm_operation(ticket,checkpoint,endpoint,b"view",os.urandom(8)))
            print(f"Turn {n}, actor {actor}, original save "+(f"{die} + {bonus}" if die else "pending"))
        else:
            roll=(args.die,args.bonus) if args.action=="roll" else None
            play_action(ticket,checkpoint[:SNAP.size],endpoint,args.turn,args.request,args.actor,roll)
