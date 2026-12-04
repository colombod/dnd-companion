"""Authenticated private-table operations and the DM's durable, local ruling."""
import argparse
import hmac
import json
import os
from pathlib import Path
import secrets
import socket
import sqlite3
import struct

from puck_player import ENDPOINT

LEAVE, REQUEST, FETCH, ACK = range(3, 7)
PUBLIC = struct.Struct("!B8sI8sIBBbB")  # opcode, table, seat, challenge, request, phase, die, bonus, reserved


def signed_reply(ticket, op, request):
    challenge = secrets.token_bytes(8)
    group = bytes.fromhex(ticket["group"])
    key = bytes.fromhex(ticket["key"])
    body = PUBLIC.pack(op,group,ticket["player"],challenge,request,0,0,0,0)
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
        sock.settimeout(2)
        sock.connect(ENDPOINT)
        sock.send(body+hmac.digest(key,body,"sha256"))
        packet=sock.recv(256)
    if len(packet)!=61 or not hmac.compare_digest(packet[29:],hmac.digest(key,packet[:29],"sha256")):
        raise ValueError("Unauthenticated table reply")
    reply=PUBLIC.unpack(packet[:29])
    if reply[:4]!=(op|128,group,ticket["player"],challenge) or (op!=7 and reply[4]!=request):
        raise ValueError("Mismatched table reply")
    return body,packet[:29]


def exchange(ticket, op, request, trace=None):
    body,packet=signed_reply(ticket,op,request)
    reply=PUBLIC.unpack(packet)
    if reply[-1]:raise ValueError("Unsupported public reply")
    if trace is not None:trace.append((body.hex(),packet[:29].hex()))
    return reply[5:8]


class Ledger:
    def __init__(self,path):
        self.db=sqlite3.connect(path)
        self.db.execute("""CREATE TABLE IF NOT EXISTS saves (
            campaign TEXT, dm INTEGER, request INTEGER, dc INTEGER NOT NULL, adjustment INTEGER NOT NULL,
            die INTEGER, bonus INTEGER, PRIMARY KEY(campaign,dm,request))""")

    def prepare(self,ticket,request,dc,adjustment):
        ident=(ticket["group"],ticket["player"],request)
        with self.db:
            self.db.execute("INSERT OR IGNORE INTO saves VALUES(?,?,?,?,?,NULL,NULL)",(*ident,dc,adjustment))
            if self.db.execute("SELECT dc,adjustment FROM saves WHERE campaign=? AND dm=? AND request=?",ident).fetchone()!=(dc,adjustment):
                raise ValueError("This request already has a different ruling")
        return ident

    def receive(self,ident,reply):
        phase,die,bonus=reply
        if phase not in (2,3) or not 1<=die<=20:raise ValueError("No rolled save")
        with self.db:
            changed=self.db.execute("""UPDATE saves SET die=?,bonus=? WHERE campaign=? AND dm=? AND request=?
                AND die IS NULL""",(die,bonus,*ident)).rowcount
            row=self.db.execute("SELECT die,bonus,dc,adjustment FROM saves WHERE campaign=? AND dm=? AND request=?",ident).fetchone()
            if not row or row[:2]!=(die,bonus):raise ValueError("Conflicting public roll")
        return bool(changed),die+bonus+row[3],row[2]


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action",choices=["leave","ask","collect"])
    parser.add_argument("--ticket",type=Path,required=True)
    parser.add_argument("--ledger",type=Path)
    parser.add_argument("--request",type=int,default=1)
    parser.add_argument("--adjustment",type=int,default=0)
    parser.add_argument("--dc",type=int,default=15)
    a=parser.parse_args()
    os.umask(0o077)
    ticket=json.loads(a.ticket.read_text())
    if a.action=="leave":
        exchange(ticket,LEAVE,0)
        print("Seat left the table")
    else:
        if a.ledger is None:parser.error("DM actions require a private --ledger")
        ledger=Ledger(a.ledger)
        if a.action=="ask":
            ledger.prepare(ticket,a.request,a.dc,a.adjustment)
            exchange(ticket,REQUEST,a.request)
            print("Dexterity save requested")
        else:
            ident=(ticket["group"],ticket["player"],a.request)
            reply=exchange(ticket,FETCH,a.request)
            fresh,total,dc=ledger.receive(ident,reply)
            exchange(ticket,ACK,a.request)
            print(f"Recorded={fresh}, DM total={total}, DC={dc}")
