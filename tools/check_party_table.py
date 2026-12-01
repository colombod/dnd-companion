"""Four independent dial stores, one host, and an interruptible message queue."""
from itertools import combinations, permutations
from pathlib import Path
import sqlite3
from tempfile import TemporaryDirectory


HOST = "Orphen"
GUESTS = ("Igrisbaldo", "Vesper", "Ember")
PARTY = "Lanterns"
CAST = 17
# Synthetic stable board IDs and one character per dial in this fixture.
BOARD = {name: idx for idx, name in enumerate((HOST, *GUESTS), 101)}


class Dial:
    def __init__(self, root, name):
        self.path = Path(root) / f"{BOARD[name]}.db"
        self.name = name
        self.ready = set()
        with self.open() as db:
            db.executescript("""
                create table if not exists member(party, board, primary key(party,board));
                create table if not exists state(slots, concentrating);
                insert into state select 2,null where not exists(select 1 from state);
                create table if not exists cast(id primary key);
                create table if not exists offer(id,party,board,character,primary key(id,board));
                create table if not exists receipt(id,party,board,character,primary key(id,party,board,character));
            """)

    def open(self):
        return sqlite3.connect(self.path)

    def remember(self, board):
        with self.open() as db:
            db.execute("insert or ignore into member values (?,?)", (PARTY, board))

    def reconnect(self, party, board):
        with self.open() as db:
            if party == PARTY and db.execute("select 1 from member where party=? and board=?",
                                             (party, board)).fetchone():
                self.ready.add(board)

    def confirm(self, selected, interrupt=False):
        with self.open() as db:
            if db.execute("select 1 from cast where id=?", (CAST,)).fetchone():
                return
            roster = {row[0] for row in db.execute("select board from member where party=?", (PARTY,))}
            assert len(set(selected)) == len(selected) <= 3
            assert all(BOARD[name] in roster for name in selected)
            assert db.execute("update state set slots=slots-1, concentrating=? where slots>0",
                              (CAST,)).rowcount == 1
            db.execute("insert into cast values (?)", (CAST,))
            for name in selected:
                db.execute("insert into offer values (?,?,?,?)", (CAST, PARTY, BOARD[name], name))
                if interrupt:
                    db.rollback()
                    return
            if interrupt:
                db.rollback()

    def receive(self, offer, sender):
        cast, party, board, character = offer
        if (party, board, character) != (PARTY, BOARD[self.name], self.name) or sender not in self.ready:
            return
        with self.open() as db:
            db.execute("insert or ignore into receipt values (?,?,?,?)", offer)


def scenario(root, selected, order):
    host = Dial(root, HOST)
    guests = {n: Dial(root, n) for n in GUESTS}
    for guest in guests.values():  # Completed host/member handshakes.
        host.remember(BOARD[guest.name])
        guest.remember(BOARD[HOST])
    host.confirm(selected, interrupt=True)
    host = Dial(root, HOST)
    host.confirm(selected)
    host = Dial(root, HOST)
    host.confirm(selected)  # Same confirmation after power loss.
    with host.open() as db:
        assert db.execute("select * from state").fetchall() == [(1, CAST)]
        offers = list(db.execute("select * from offer"))
        assert sorted(row[2] for row in offers) == sorted(BOARD[n] for n in selected)
    assert not host.ready
    for name in order:
        guest = guests[name] = Dial(root, name)
        guest.reconnect("Another party", BOARD[HOST])
        assert not guest.ready
        for offer in offers:
            guest.receive(offer, BOARD[HOST])  # Offline delivery attempt.
        with guest.open() as db:
            assert db.execute("select count(*) from receipt").fetchone() == (0,)
        host.reconnect(PARTY, BOARD[name])
        guest.reconnect(PARTY, BOARD[HOST])
        for offer in reversed(offers):
            # Deliberately deliver even misaddressed packets to every app.
            guest.receive(offer, BOARD[HOST])
            guest.receive(offer, BOARD[HOST])
        with guest.open() as db:
            expected = [(CAST, PARTY, BOARD[name], name)] if name in selected else []
            assert db.execute("select * from receipt").fetchall() == expected
    assert host.ready == {BOARD[n] for n in GUESTS}


if __name__ == "__main__":
    cases = 0
    for count in range(4):
        for selected in combinations(GUESTS, count):
            for order in permutations(GUESTS):
                with TemporaryDirectory() as root:
                    scenario(root, selected, order)
                cases += 1
    print(f"{cases} four-dial scenarios passed (all target subsets × all rejoin orders).")
