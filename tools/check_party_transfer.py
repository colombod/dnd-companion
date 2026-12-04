"""Crash a SQLite writer mid-handoff; reopen each dial from its own file."""
import os
import sqlite3
from contextlib import closing
from itertools import product
from pathlib import Path
from tempfile import TemporaryDirectory

# One authenticated, immutable offer in this fixture (party, endpoints,
# character IDs, sequence, item, quantity). Both endpoints reuse this ID.
KEY = "Lanterns/board-A:Orphen/board-B:Vesper/42/healing-potion/1"
CUTS = ("before write", "after inventory", "before commit", "after commit")


def create(path, count):
    with closing(sqlite3.connect(path)) as db:
        db.executescript("""
            create table inventory (count integer not null check(count >= 0));
            create table journal (id text primary key, status text not null);
        """)
        db.execute("insert into inventory values (?)", (count,))
        db.commit()


def entry(db):
    row = db.execute("select status from journal where id=?", (KEY,)).fetchone()
    return row[0] if row else None


def snapshot(path):
    with closing(sqlite3.connect(path)) as db:
        return db.execute("select count from inventory").fetchone()[0], entry(db)


def fault(point, cut):
    if point == cut:
        os._exit(77)  # OS closes the child process, including its database.


def transact(path, operation, decision, cut=None):
    with closing(sqlite3.connect(path)) as db:
        db.execute("begin immediate")
        previous = entry(db)
        if operation == "reserve" and previous is None:
            delta, status = -1, "reserved"
        elif operation == "receive" and previous is None:
            delta, status = int(decision == "accepted"), decision
        elif operation == "ack" and previous == "reserved":
            delta = int(decision == "declined")
            status = "returned" if delta else "sent"
        else:
            return previous
        fault("before write", cut)
        db.execute("update inventory set count=count+?", (delta,))
        fault("after inventory", cut)
        db.execute("insert or replace into journal values (?,?)", (KEY, status))
        fault("before commit", cut)
        db.commit()
        fault("after commit", cut)
        return status


def interrupt(*args):
    pid = os.fork()
    if pid == 0:
        transact(*args)
        os._exit(1)
    _, status = os.waitpid(pid, 0)
    assert os.waitstatus_to_exitcode(status) == 77


def check(sender, receiver):
    # Comparing independent, durable snapshots between messages only.
    stock, outgoing = snapshot(sender)
    received, receipt = snapshot(receiver)
    transit = int(outgoing == "reserved" and receipt != "accepted")
    assert stock + received + transit == 1
    assert received == int(receipt == "accepted")
    if outgoing in ("sent", "returned"):
        assert receipt == ("accepted" if outgoing == "sent" else "declined")


def scenario(root, choice, reserve_cut, receive_cut, ack_cut):
    sender, receiver = root / "orphen.db", root / "vesper.db"
    create(sender, 1)
    create(receiver, 0)
    interrupt(sender, "reserve", None, reserve_cut)
    check(sender, receiver)
    assert transact(sender, "reserve", None) == "reserved"
    interrupt(receiver, "receive", choice, receive_cut)
    check(sender, receiver)
    receipt = transact(receiver, "receive", choice)
    assert receipt == choice
    # Drop the first receipt. Recreate both endpoints from disk with no message
    # state. Replay the same offer; even a changed response cannot undo receipt.
    check(sender, receiver)
    assert snapshot(sender) == (0, "reserved")
    assert transact(sender, "reserve", None) == "reserved"
    opposite = "declined" if choice == "accepted" else "accepted"
    receipt = transact(receiver, "receive", opposite)
    assert receipt == choice
    # Only a receipt actually read from Vesper may reach the ACK handler.
    interrupt(sender, "ack", receipt, ack_cut)
    check(sender, receiver)
    transact(sender, "ack", receipt)
    transact(receiver, "receive", choice)
    transact(sender, "ack", receipt)
    check(sender, receiver)
    expected = ((0, "sent"), (1, "accepted")) if choice == "accepted" else (
        (1, "returned"), (0, "declined"))
    assert (snapshot(sender), snapshot(receiver)) == expected


if __name__ == "__main__":
    cases = 0
    for choice in ("accepted", "declined"):
        for cuts in product(CUTS, repeat=3):
            with TemporaryDirectory() as tmp:
                scenario(Path(tmp), choice, *cuts)
            cases += 1
    print(f"{cases} independent-store transfer scenarios passed with forced process exits.")
