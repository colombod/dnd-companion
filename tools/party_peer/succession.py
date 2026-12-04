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


def puck(ticket, op, payload=b""):
    key = bytes.fromhex(ticket["key"])
    challenge = os.urandom(8)
    prefix = (bytes.fromhex(ticket["group"]), ticket["player"], challenge)
    body = HEADER.pack(b"QT1", op, *prefix) + payload
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as conn:
        conn.settimeout(2)
        conn.connect(ENDPOINT)
        conn.send(body + hmac.digest(key, body, "sha256"))
        data = conn.recv(1024)
    expected = HEADER.pack(b"QT1", op | 128, *prefix)
    if not data.startswith(expected) or not hmac.compare_digest(data[-32:], hmac.digest(key, data[:-32], "sha256")):
        raise ValueError("Invalid checkpoint response")
    return data[HEADER.size:-32]


def vote_after_loss(ticket, checkpoint, database, endpoint):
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
                    puck(ticket, 2)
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
        if candidate != nominated or nominated not in guests[:-1] or len(set([founder, *guests])) != 8:
            raise ValueError("Invalid successor or electorate")
        if not (turn and request and proposal and 1 <= die <= 20 and actor in [founder, *guests]):
            raise ValueError("Invalid encounter checkpoint")
        self.db = sqlite3.connect(path)
        self.db.executescript("""
            CREATE TABLE IF NOT EXISTS current(id INTEGER PRIMARY KEY CHECK(id=1), checkpoint BLOB);
            CREATE TABLE IF NOT EXISTS votes(seat INTEGER PRIMARY KEY, endorsement BLOB NOT NULL);
            CREATE TABLE IF NOT EXISTS rolls(campaign BLOB, proposal INTEGER, request INTEGER, actor INTEGER,
                die INTEGER, bonus INTEGER, PRIMARY KEY(campaign,proposal,request,actor));
        """)
        with self.db:
            self.db.execute("INSERT OR IGNORE INTO current VALUES(1,?)", (checkpoint,))
            if self.db.execute("SELECT checkpoint FROM current").fetchone() != (checkpoint,):
                raise ValueError("Different checkpoint in successor store")
        self.guests = guests

    def vote(self, seat, endorsement):
        if seat not in self.guests:
            raise ValueError("Unknown seat")
        i = self.guests.index(seat)
        if not hmac.compare_digest(digest(endorsement), self.commitments[32*i:32*i+32]):
            raise ValueError("Vote does not match the sealed turn and candidate")
        with self.db:
            self.db.execute("INSERT OR IGNORE INTO votes VALUES(?,?)", (seat, endorsement))
            if self.count() >= 5:
                self.accept_roll(self.frame)
        return self.count()

    def count(self):
        return self.db.execute("SELECT COUNT(*) FROM votes").fetchone()[0]

    def accept_roll(self, frame):
        if self.count() < 5 or frame != self.frame:
            raise ValueError("No authority for this result")
        group, _, proposal, request, _, _, _, founder, face, bonus, *_ = SNAP.unpack(frame)
        with self.db:
            row = self.db.execute("INSERT OR IGNORE INTO rolls VALUES(?,?,?,?,?,?)",
                                  (group, proposal, request, founder, face, bonus))
        return bool(row.rowcount)

    def certificate(self):
        if self.count() < 5:
            raise ValueError("Still waiting for a majority")
        ballots = dict(self.db.execute("SELECT seat,endorsement FROM votes"))
        return self.frame + b"".join(ballots.get(seat, bytes(32)) for seat in self.guests)


def verify(ticket, checkpoint, certificate):
    """Each observer checks the actual majority against its own puck-authenticated snapshot."""
    if len(certificate) != len(checkpoint) or certificate[:SNAP.size] != checkpoint[:SNAP.size]:
        raise ValueError("Stale result")
    if bytes.fromhex(ticket["group"]) != checkpoint[:8]:
        raise ValueError("Different party")
    votes = sum(hmac.compare_digest(digest(certificate[i:i+32]), checkpoint[i:i+32])
                for i in range(SNAP.size,len(checkpoint),32))
    if votes < 5:
        raise ValueError("No majority")
    return SNAP.unpack(certificate[:SNAP.size])


def serve(sock, successor):
    """Process one peer datagram. Duplicates return the same durable result."""
    body, address = sock.recvfrom(1024)
    if body[:4] == b"vote" and len(body) == 40:
        try:
            count = successor.vote(int.from_bytes(body[4:8], "big"), body[8:])
        except ValueError:
            count = 0
        response = bytes([count])
    elif body == b"read" + digest(successor.frame):
        try:
            response = successor.certificate()
        except ValueError:
            response = b"waiting"
    else:
        return
    sock.sendto(response, address)


def reconcile(leader, ticket):
    certificate = leader.certificate()
    returned = puck(ticket, 3, certificate)
    # Both writes are idempotent. A crash here leaves the old puck able
    # to resend its original roll before it receives acknowledgement.
    leader.accept_roll(returned)
    puck(ticket, 4, returned)


def watch_return(database, checkpoint, ticket):
    leader = Successor(database, checkpoint, ticket["player"])
    retry = threading.Event()
    while True:
        try:
            if leader.count() >= 5:
                reconcile(leader, ticket)
                return
        except (OSError, ValueError):
            # The old radio may stay offline for an entire turn.
            pass
        retry.wait(1)


def run_server(database, checkpoint_path, candidate, address, ready=None, ticket_path=None):
    from pathlib import Path
    successor = Successor(database, Path(checkpoint_path).read_bytes(), candidate)
    if ticket_path:
        ticket = json.loads(Path(ticket_path).read_text())
        if ticket["player"] != candidate:
            raise ValueError("Seat credential does not belong to the elected candidate")
        threading.Thread(target=watch_return, args=(database, Path(checkpoint_path).read_bytes(), ticket),
                         daemon=True).start()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(address)
        if ready:
            ready.send(sock.getsockname())
        while True:
            serve(sock, successor)


if __name__ == "__main__":
    import argparse
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--database", required=True)
    parser.add_argument("--checkpoint", required=True)
    parser.add_argument("--ticket", required=True, help="Private seat ticket for automatic reconciliation")
    parser.add_argument("--candidate", required=True, type=int)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=45872)
    args = parser.parse_args()
    run_server(args.database, args.checkpoint, args.candidate, (args.bind, args.port), ticket_path=args.ticket)
