"""Durable successor for one sealed Lanterns turn. No internet or time authority."""
import hashlib
import hmac
import json
import os
import socket
import sqlite3
import struct
import threading

from puck_player import ENDPOINT

HEADER = struct.Struct("!3sB8sI8s")
SNAP = struct.Struct("!8s8s6IBb7I")
WIDTH = 32
GUESTS = 7
VOTE = b"QV01"


def digest(data):
    return hashlib.sha256(data).digest()


def token(ticket, frame):
    return hmac.digest(bytes.fromhex(ticket["key"]), VOTE + frame, "sha256")


def puck(ticket, op, payload=b"", endpoint=ENDPOINT):
    key = bytes.fromhex(ticket["key"])
    challenge = os.urandom(8)
    prefix = (bytes.fromhex(ticket["group"]), ticket["player"], challenge)
    body = HEADER.pack(b"QT1", op, *prefix) + payload
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as conn:
        conn.settimeout(2)
        conn.connect(endpoint)
        conn.send(body + hmac.digest(key, body, "sha256"))
        data = conn.recv(1024)
    expected = HEADER.pack(b"QT1", op | 128, *prefix)
    if not data.startswith(expected) or not hmac.compare_digest(data[-32:], hmac.digest(key, data[:-32], "sha256")):
        raise ValueError("Invalid checkpoint response")
    return data[HEADER.size:-32]


def vote_after_loss(ticket, checkpoint, database, endpoint, previous_host=ENDPOINT):
    """Persist the seat's decision before sending, then safely retry over UDP."""
    frame = checkpoint[:SNAP.size]
    group, epoch, *fields = SNAP.unpack(frame)
    voters = fields[-7:]
    seat = ticket["player"]
    if group.hex() != ticket["group"] or seat not in voters:
        raise ValueError("Not a member of this checkpoint")
    proof = token(ticket, frame)
    offset = SNAP.size + voters.index(seat)*WIDTH
    if digest(proof) != checkpoint[offset:offset+WIDTH]:
        raise ValueError("Seat key does not match the checkpoint")
    with sqlite3.connect(database) as db:
        db.execute("CREATE TABLE IF NOT EXISTS choices(epoch BLOB PRIMARY KEY, frame BLOB)")
        key = group + epoch
        previous = db.execute("SELECT frame FROM choices WHERE epoch=?", (key,)).fetchone()
        if previous is None:
            for _ in range(2):
                try:
                    puck(ticket, 7 if fields[6]==0 else 2, endpoint=previous_host)
                except (TimeoutError, ConnectionError):
                    continue
                except OSError as exc:
                    # A route to a vanished AP may already be gone.
                    import errno
                    if exc.errno not in (errno.ENETUNREACH, errno.EHOSTUNREACH, errno.ENETDOWN):
                        raise
                    continue
                raise ValueError("Original coordinator is still reachable")
            db.execute("INSERT OR IGNORE INTO choices VALUES(?,?)", (key, frame))
            previous = db.execute("SELECT frame FROM choices WHERE epoch=?", (key,)).fetchone()
        if previous != (frame,):
            raise ValueError("Already voted for another checkpoint in this term")
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as conn:
        conn.settimeout(2)
        conn.connect(endpoint)
        conn.send(b"vote"+struct.pack("!I",seat)+proof)
        reply = conn.recv(2)
    if len(reply)!=1 or not 1<=reply[0]<=7:
        raise ValueError("Successor rejected endorsement")
    return reply[0]


class Successor:
    def __init__(self, path, checkpoint, candidate):
        if len(checkpoint) != SNAP.size + GUESTS * WIDTH:
            raise ValueError("Incomplete checkpoint")
        self.frame = checkpoint[:SNAP.size]
        self.commitments = checkpoint[SNAP.size:]
        group, nonce, proposal, request, nominated, turn, actor, founder, die, bonus, *guests = SNAP.unpack(self.frame)
        if candidate != nominated or nominated not in (guests if die==0 else guests[:-1]) or len(set([founder, *guests])) != 8:
            raise ValueError("Invalid successor or electorate")
        if not (turn and request and proposal and 0 <= die <= 20 and (die or bonus==0) and actor in [founder, *guests]):
            raise ValueError("Invalid encounter checkpoint")
        self.db = sqlite3.connect(path)
        self.db.executescript("""
            CREATE TABLE IF NOT EXISTS current(id INTEGER PRIMARY KEY CHECK(id=1), checkpoint BLOB);
            CREATE TABLE IF NOT EXISTS votes(seat INTEGER PRIMARY KEY, endorsement BLOB NOT NULL);
            CREATE TABLE IF NOT EXISTS requests(id INTEGER PRIMARY KEY, turn INTEGER, actor INTEGER);
            CREATE TABLE IF NOT EXISTS turns(n INTEGER PRIMARY KEY, actor INTEGER NOT NULL);
            CREATE TABLE IF NOT EXISTS rolls(campaign BLOB, proposal INTEGER, request INTEGER, actor INTEGER,
                die INTEGER, bonus INTEGER, PRIMARY KEY(campaign,proposal,request,actor));
        """)
        with self.db:
            self.db.execute("INSERT OR IGNORE INTO current VALUES(1,?)", (checkpoint,))
            if self.db.execute("SELECT checkpoint FROM current").fetchone() != (checkpoint,):
                raise ValueError("Different checkpoint in successor store")
        self.guests = guests
        self.founder = founder

    def vote(self, seat, endorsement):
        if seat not in self.guests:
            raise ValueError("Unknown seat")
        i = self.guests.index(seat)
        if not hmac.compare_digest(digest(endorsement), self.commitments[32*i:32*i+32]):
            raise ValueError("Vote does not match the sealed turn and candidate")
        with self.db:
            self.db.execute("INSERT OR IGNORE INTO votes VALUES(?,?)", (seat, endorsement))
            if self.count() >= 5:
                _,_,_,_,_,turn,actor,_,die,*_ = SNAP.unpack(self.frame)
                self.db.execute("INSERT OR IGNORE INTO turns VALUES(?,?)", (turn,actor))
                if die:
                    self.accept_roll(self.frame)
        return self.count()

    def count(self):
        return self.db.execute("SELECT COUNT(*) FROM votes").fetchone()[0]

    def accept_roll(self, frame):
        matches = (len(frame)==SNAP.size and
                   frame[:40]==self.frame[:40] and frame[42:]==self.frame[42:] and
                   (not self.frame[40] or frame==self.frame))
        if self.count() < 5 or not matches or not 1<=frame[40]<=20:
            raise ValueError("No authority for this result")
        group, _, proposal, request, _, _, _, founder, face, bonus, *_ = SNAP.unpack(frame)
        with self.db:
            row = self.db.execute("INSERT OR IGNORE INTO rolls VALUES(?,?,?,?,?,?)",
                                  (group, proposal, request, founder, face, bonus))
            stored = self.db.execute("SELECT die,bonus FROM rolls WHERE campaign=? AND proposal=? AND request=? AND actor=?",
                                     (group,proposal,request,founder)).fetchone()
            if stored!=(face,bonus):
                raise ValueError("Conflicting result for the same action")
        return bool(row.rowcount)

    def certificate(self):
        if self.count() < 5:
            raise ValueError("Still waiting for a majority")
        ballots = dict(self.db.execute("SELECT seat,endorsement FROM votes"))
        return self.frame + b"".join(ballots.get(seat, bytes(32)) for seat in self.guests)


def verify(ticket, checkpoint, certificate):
    """Each observer checks the actual majority against its own puck-authenticated snapshot."""
    if len(checkpoint)!=SNAP.size+GUESTS*WIDTH or len(certificate) != len(checkpoint) or certificate[:SNAP.size] != checkpoint[:SNAP.size]:
        raise ValueError("Stale result")
    if bytes.fromhex(ticket["group"]) != checkpoint[:8]:
        raise ValueError("Different party")
    votes = sum(hmac.compare_digest(digest(certificate[i:i+32]), checkpoint[i:i+32])
                for i in range(SNAP.size,len(checkpoint),32))
    if votes < 5:
        raise ValueError("No majority")
    return SNAP.unpack(certificate[:SNAP.size])


def serve(sock, successor, dm_key=None, action_keys=None, addresses=None):
    """Process one peer datagram. Duplicates return the same durable result."""
    body, address = sock.recvfrom(1024)
    if addresses is not None and body==b"QWR2"+successor.frame[:16] and address[1]==45871:
        # Discovery only suggests an address; reconciliation authenticates the puck.
        addresses.append(address)
        return
    if body[:4] in (b"ask2",b"die2") and len(body)==50 and successor.count()>=5:
        op,turn,req,actor,die,bonus=struct.unpack("!4sIIIBb",body[:18])
        key=dm_key if op==b"ask2" else (action_keys or {}).get(actor)
        if not key or not hmac.compare_digest(body[18:],hmac.digest(key,body[:18],"sha256")):
            return
        group,_,proposal,original,*_=SNAP.unpack(successor.frame)
        with successor.db:
            request=successor.db.execute("SELECT turn,actor FROM requests WHERE id=?",(req,)).fetchone()
            if op==b"ask2":
                if die or bonus or (request and request!=(turn,actor)):return
                if not request:
                    latest=successor.db.execute("SELECT max(id) FROM requests").fetchone()[0] or original
                    active=successor.db.execute("SELECT n,actor FROM turns ORDER BY n DESC LIMIT 1").fetchone()
                    if req!=latest+1 or active!=(turn,actor):return
                    successor.db.execute("INSERT INTO requests VALUES(?,?,?)",(req,turn,actor))
            else:
                if request!=(turn,actor) or not 1<=die<=20:return
                identity=(group,proposal,req,actor)
                saved=successor.db.execute("SELECT die,bonus FROM rolls WHERE campaign=? AND proposal=? AND request=? AND actor=?",identity).fetchone()
                if saved and saved!=(die,bonus):return
                successor.db.execute("INSERT OR IGNORE INTO rolls VALUES(?,?,?,?,?,?)",(*identity,die,bonus))
        response=body[:18]+hmac.digest(key,b"ok"+body[:18],"sha256")
    elif body==b"seek"+digest(successor.frame):
        # Discovery is advisory. The certificate remains the authority.
        response=b"here"+digest(successor.frame)
    elif body[:4] == b"vote" and len(body) == 40:
        try:
            count = successor.vote(int.from_bytes(body[4:8], "big"), body[8:])
        except ValueError:
            count = 0
        response = bytes([count])
    elif body[:4]==b"view" and dm_key and len(body)==44:
        payload=body[:12]
        if successor.count()<5 or not hmac.compare_digest(body[12:],hmac.digest(dm_key,payload,"sha256")):
            return
        turn,actor=successor.db.execute("SELECT n,actor FROM turns ORDER BY n DESC LIMIT 1").fetchone()
        row=successor.db.execute("SELECT die,bonus FROM rolls WHERE request=?",(SNAP.unpack(successor.frame)[3],)).fetchone()
        response=payload+struct.pack("!IIBb",turn,actor,*(row or (0,0)))
        response+=hmac.digest(dm_key,response,"sha256")
    elif body[:4]==b"turn" and dm_key and len(body)==44:
        payload=body[:12]
        if not hmac.compare_digest(body[12:],hmac.digest(dm_key,payload,"sha256")):
            return
        previous,actor=struct.unpack("!II",payload[4:])
        if successor.count()<5 or actor not in [successor.founder,*successor.guests] or previous==0xffffffff:
            return
        with successor.db:
            current=successor.db.execute("SELECT max(n) FROM turns").fetchone()[0]
            if previous==current:
                successor.db.execute("INSERT INTO turns VALUES(?,?)",(previous+1,actor))
            elif successor.db.execute("SELECT actor FROM turns WHERE n=?",(previous+1,)).fetchone()!=(actor,):
                return
        response=b"done"+payload[4:]+hmac.digest(dm_key,b"done"+payload[4:],"sha256")
    elif body == b"read" + digest(successor.frame):
        try:
            response = successor.certificate()
        except ValueError:
            response = b"waiting"
    else:
        return
    sock.sendto(response, address)


def reconcile(leader, ticket, endpoint=ENDPOINT):
    certificate = leader.certificate()
    returned = puck(ticket, 3, certificate,endpoint)
    if not leader.frame[40]:
        turn,actor=leader.db.execute("SELECT n,actor FROM turns ORDER BY n DESC LIMIT 1").fetchone()
        puck(ticket,9,leader.frame[8:16]+struct.pack("!II",turn,actor),endpoint)
        if returned[40]==0:
            return False
    # Both writes are idempotent. A crash here leaves the old puck able
    # to resend its original roll before it receives acknowledgement.
    leader.accept_roll(returned)
    puck(ticket, 4, returned,endpoint)
    return True


def watch_return(database, checkpoint, ticket, endpoint, addresses, listen):
    leader = Successor(database, checkpoint, ticket["player"])
    retry = threading.Event()
    discovery=None
    synced=None
    while True:
        try:
            if leader.count() >= 5:
                if listen and discovery is None:
                    discovery=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
                    try:
                        discovery.bind(("",45872))
                        discovery.setblocking(False)
                    except OSError:
                        discovery.close()
                        discovery=None
                if discovery is not None:
                    try:
                        data,peer=discovery.recvfrom(128)
                        if data==b"QWR2"+leader.frame[:16] and peer[1]==45871:addresses.append(peer)
                    except BlockingIOError:pass
                observed=bool(addresses)
                if observed:
                    hint=addresses.pop()
                    if hint!=endpoint:
                        puck(ticket,7,endpoint=hint)
                        endpoint=hint
                turn=leader.db.execute("SELECT MAX(n) FROM turns").fetchone()[0]
                if observed or synced!=(endpoint,turn):
                    if reconcile(leader,ticket,endpoint):
                        if leader.frame[40]:return
                        synced=(endpoint,turn)
        except (OSError, ValueError):
            # The old radio may stay offline for an entire turn.
            pass
        retry.wait(1)


def run_server(database, checkpoint_path, candidate, address, ready=None, ticket_path=None, original=ENDPOINT, wrapped_path=None):
    from pathlib import Path
    successor = Successor(database, Path(checkpoint_path).read_bytes(), candidate)
    from collections import deque
    addresses=deque(maxlen=1)
    dm_key=None
    action_keys={}
    if ticket_path:
        ticket = json.loads(Path(ticket_path).read_text())
        if ticket["player"] != candidate:
            raise ValueError("Seat credential does not belong to the elected candidate")
        if wrapped_path:
            wrapped=Path(wrapped_path).read_bytes()
            pad=hmac.digest(bytes.fromhex(ticket["key"]),b"QK02"+successor.frame,"sha256")
            dm_key=bytes(x^y for x,y in zip(wrapped,pad,strict=True))
            for seat in successor.guests:
                key_file=Path(wrapped_path).with_suffix(f".{seat}.wrapped")
                if key_file.exists():
                    data=b"QW02"+successor.frame+struct.pack("!I",seat)
                    pad=hmac.digest(bytes.fromhex(ticket["key"]),data,"sha256")
                    action_keys[seat]=bytes(x^y for x,y in zip(key_file.read_bytes(),pad,strict=True))
        threading.Thread(target=watch_return, args=(database, Path(checkpoint_path).read_bytes(), ticket,original,addresses,address[1]!=45872),
                         daemon=True).start()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(address)
        if ready:
            ready.send(sock.getsockname())
        while True:
            serve(sock, successor, dm_key, action_keys, addresses)


if __name__ == "__main__":
    import argparse
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--database", required=True)
    parser.add_argument("--checkpoint", required=True)
    parser.add_argument("--old-host",default=ENDPOINT[0])
    parser.add_argument("--wrapped-key",help="Candidate-specific DM command credential")
    parser.add_argument("--ticket", required=True, help="Private seat ticket for automatic reconciliation")
    parser.add_argument("--candidate", required=True, type=int)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=45872)
    args = parser.parse_args()
    run_server(args.database, args.checkpoint, args.candidate, (args.bind, args.port), ticket_path=args.ticket,original=(args.old_host,ENDPOINT[1]),wrapped_path=args.wrapped_key)
