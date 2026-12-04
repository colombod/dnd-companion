"""Crash and replay one pending guest-DM save with independent SQLite dial stores."""
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
from tempfile import TemporaryDirectory

from check_party_dm import DM, HOST, INIT, PLAYERS, SAVE, SAVERS, Table

# Immutable party/session/request/board/character key. This fixture has one encounter.
KEY = "lanterns/session7/save2/orphen-board/orphen"
CRASH = 73


def packet(kind, **fields):
    return json.dumps({"kind": kind, "key": KEY, **fields}, sort_keys=True).encode()


def initialize(root, adjustment):
    table = Table()
    totals = table.ask(1, "Initiative", PLAYERS, INIT)
    order = sorted(totals, key=totals.get, reverse=True)
    for name in (*PLAYERS, DM):
        with sqlite3.connect(root / name) as db:
            db.execute("create table journal (key text primary key, frame blob)")
            if name == DM:
                db.execute("create table encounter (round integer, actor text, roster text)")
                db.execute("insert into encounter values (?,?,?)", (2, order[1], json.dumps(order)))
                db.execute("create table secret (key text primary key, dc integer, adjustment integer)")
                db.execute("insert into secret values (?,?,?)", (KEY, 15, adjustment))
                db.execute("create table verdict (key text primary key, passed integer)")
            elif name in SAVERS:
                db.execute("create table prompt (kind text)")
                db.execute("insert into prompt values ('Dexterity save')")
            if name == "Orphen":
                # The one physical roll is committed before delivery. Retries read it back.
                db.execute("insert into journal values (?,?)", (KEY, packet("reply", total=sum(SAVE[name]))))


def saved(root, name):
    with sqlite3.connect(root / name) as db:
        return db.execute("select frame from journal where key=?", (KEY,)).fetchone()


def receive(root, name, wire, cut=None):
    with sqlite3.connect(root / name) as db:
        msg = json.loads(wire)
        assert msg["key"] == KEY and msg["kind"] == "reply"
        new = db.execute("insert or ignore into journal values (?,?)", (KEY, wire))
        if name == DM and new.rowcount:
            dc, adj = db.execute("select dc,adjustment from secret where key=?", (KEY,)).fetchone()
            db.execute("insert into verdict values (?,?)", (KEY, msg["total"] + adj >= dc))
        if cut == "before":
            os._exit(CRASH)
        db.commit()
        if cut == "after":
            os._exit(CRASH)


def encounter(root):
    with sqlite3.connect(root / DM) as db:
        return db.execute("select * from encounter").fetchall()


def replay(root, victim, cut, adjustment):
    initialize(root, adjustment)
    original = encounter(root)
    assert original == [(2, "Vesper", json.dumps(["Orphen", "Vesper", "Ember", "Igrisbaldo"]))]
    trace = []

    def forward(sender, destination, crash=None):
        wire, = saved(root, sender)
        trace.append((sender, destination, wire))
        if crash:
            worker = subprocess.run([sys.executable, __file__, str(root), destination, crash],
                                    input=wire, check=False)
            assert worker.returncode == CRASH
        else:
            receive(root, destination, wire)

    if victim == DM:
        forward("Orphen", HOST)
    forward("Orphen" if victim == HOST else HOST, victim, cut)
    # The dead process has no live connection. Observe SQLite crash recovery.
    assert bool(saved(root, victim)) == (cut == "after")
    assert encounter(root) == original
    if victim == HOST or cut == "before":
        assert saved(root, DM) is None
    for _ in range(2):  # Lose first acknowledgement. Resend from durable state.
        forward("Orphen", HOST)
        forward(HOST, DM)
        ack = packet("ack")
        trace.append((DM, HOST, ack))
    trace.append((HOST, "Orphen", ack))
    with sqlite3.connect(root / "Orphen") as db:
        db.execute("create table acknowledgement (key text primary key)")
        db.execute("insert into acknowledgement values (?)", (json.loads(ack)["key"],))
    with sqlite3.connect(root / DM) as db:
        assert db.execute("select * from verdict").fetchall() == [(KEY, int(11 + adjustment >= 15))]
        assert db.execute("select * from journal").fetchall() == [(KEY, packet("reply", total=11))]
        assert db.execute("select * from secret").fetchall() == [(KEY, 15, adjustment)]
    assert encounter(root) == original
    snapshots = []
    for name in PLAYERS:
        with sqlite3.connect(root / name) as db:
            snapshots.append(tuple(db.iterdump()))
    return trace, snapshots


if __name__ == "__main__" and len(sys.argv) > 1:
    receive(Path(sys.argv[1]), sys.argv[2], sys.stdin.buffer.read(), sys.argv[3])
elif __name__ == "__main__":
    for victim in (HOST, DM):
        for cut in ("before", "after"):
            outcomes = []
            for adj in (-4, 2, 5):
                with TemporaryDirectory() as tmp:
                    outcomes.append(replay(Path(tmp), victim, cut, adj))
            assert outcomes[0] == outcomes[1] == outcomes[2]
            print(f"{victim} crash {cut} commit: round 2, Vesper; one save; privacy comparison passed")
