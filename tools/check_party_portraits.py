"""Offline transport model: one host-routed control message or portrait chunk per step."""
from collections import deque
from hashlib import sha256
from pathlib import Path
import sqlite3
from tempfile import TemporaryDirectory

from check_party_dm import DM, HOST, INIT, Table

ROSTER = (HOST, "Orphen", "Vesper")
SIZE = 48 * 48 * 2
BLOCK = 512
MAX_CHUNK = 128


def thumbnail(seed):
    # Distinct synthetic RGB565 images. No network or personal artwork.
    return b"".join((((x + seed) % 32 << 11) | (y % 64 << 5) | ((x + y) % 32)).to_bytes(2, "little")
                    for y in range(48) for x in range(48))


class Encounter:
    def __init__(self, root, chunk):
        self.table = Table()
        self.online = set((*ROSTER, DM))
        self.images = {p: thumbnail(i) for i, p in enumerate(ROSTER)}
        self.revisions = {p: sha256(data).digest() for p, data in self.images.items()}
        self.cache_path = root / "mira.sqlite"
        self.db = sqlite3.connect(self.cache_path)
        assert 0 < chunk <= MAX_CHUNK and BLOCK % chunk == 0
        self.db.execute("create table art(player primary key, revision blob, cursor integer, ready integer)")
        self.db.execute("create table block(player, start, data blob, primary key(player,start))")
        self.db.executemany("insert into art values(?,?,0,0)", self.revisions.items())
        self.db.commit()
        self.pending = {p: bytearray() for p in ROSTER}
        self.hashes = {p: sha256() for p in ROSTER}
        self.rejected = set()  # Quarantine a bad revision until a new offer.
        self.writes = 0
        self.hashed = 0
        self.chunk = chunk
        self.rotation = deque(ROSTER)
        self.control = []
        self.rolled = {}

    def ask(self):
        for p in ROSTER:
            self.control.append((DM, dict(type="ask", request=1, player=p, roll="Initiative")))

    def roll(self, p):
        assert self.table.dials[p].prompts[(1, p)] == "Initiative"
        assert p not in self.rolled
        self.rolled[p] = sum(INIT[p])
        self.control.append((p, dict(type="reply", request=1, player=p, total=self.rolled[p])))

    def cursor(self, player):
        return self.db.execute("select revision,cursor,ready from art where player=?", (player,)).fetchone()

    def stored(self, player):
        # Test oracle only. The scheduler never loads a portrait's prefix.
        rev, _, ready = self.cursor(player)
        blocks = self.db.execute("select data from block where player=? order by start", (player,))
        return rev, b"".join(row[0] for row in blocks) + bytes(self.pending[player]), ready

    def receive_chunk(self, player, revision, offset, data):
        rev, durable, ready = self.cursor(player)
        buf = self.pending[player]
        expected = durable + len(buf)
        if ((player, revision) in self.rejected or rev != revision or offset != expected or ready or
                not 0 < len(data) <= min(MAX_CHUNK, BLOCK - len(buf), SIZE - expected)):
            return expected  # Duplicate, gap or stale revision: no append, hash or write.
        buf.extend(data)
        self.hashes[player].update(data)
        self.hashed += len(data)
        end = expected + len(data)
        if len(buf) == BLOCK:
            complete = end == SIZE
            if complete and self.hashes[player].digest() != rev:
                self.rejected.add((player, rev))
                buf.clear()
                return durable
            with self.db:
                self.db.execute("insert into block values(?,?,?)", (player, durable, buf))
                self.db.execute("update art set cursor=?,ready=? where player=?", (end, complete, player))
            buf.clear()
            self.writes += 1
        return end

    def step(self):
        # A disconnected recipient cannot hold up another player's control message.
        for index, (sender, msg) in enumerate(self.control):
            if {DM, HOST, msg["player"]} <= self.online:
                self.control.pop(index)
                self.table.send(sender, msg)
                return msg["type"], msg["player"]
        for _ in ROSTER:
            player = self.rotation[0]
            self.rotation.rotate(-1)
            if not {DM, HOST, player} <= self.online:
                continue
            rev, durable, ready = self.cursor(player)
            if ready or (player, rev) in self.rejected:
                continue
            offset = durable + len(self.pending[player])
            data = self.images[player][offset:offset + self.chunk]
            self.receive_chunk(player, rev, offset, data)
            return "art", player, offset
        return None

    def reconnect(self, device):
        # Discard volatile receiver connection. Resume from committed receiver bytes.
        self.db.close()
        self.db = sqlite3.connect(self.cache_path)
        self.online.add(device)


def replay(root, lost, chunk, before_prompt):
    t = Encounter(root, chunk)
    focus = lost if lost in ROSTER else "Orphen"
    while min(len(t.stored(p)[1]) for p in ROSTER) < SIZE // 2:
        assert t.step()[0] == "art"
    assert all(len(t.stored(p)[1]) == SIZE // 2 for p in ROSTER)
    t.ask()
    if not before_prompt:
        for _ in ROSTER:
            assert t.step()[0] == "ask"
    t.online.remove(lost)
    connected = [p for p in ROSTER if {DM, HOST, p} <= t.online]
    if before_prompt:
        for _ in connected:
            assert t.step()[0] == "ask"
    for p in ROSTER:
        if (1, p) in t.table.dials[p].prompts:
            t.roll(p)
    for _ in connected:
        assert t.step()[0] == "reply"
    assert set(t.table.dials[DM].replies) == {(1, p) for p in connected}
    while t.step() is not None:
        pass
    assert len(t.stored(focus)[1]) == SIZE // 2 and not t.stored(focus)[2]
    assert all(t.stored(p)[2] for p in connected)
    t.reconnect(lost)
    while t.control:
        kind, p = t.step()
        assert kind in ("ask", "reply")
        if kind == "ask":
            t.roll(p)
    assert sorted(t.table.dials[DM].replies.values(), reverse=True) == [19, 16, 12]
    first_offsets = {}
    while (event := t.step()) is not None:
        kind, p, offset = event
        assert kind == "art"
        first_offsets.setdefault(p, offset)
    assert first_offsets == {p: SIZE // 2 for p in ROSTER if p not in connected}
    for p in ROSTER:
        assert t.stored(p) == (t.revisions[p], t.images[p], 1)
    assert len(t.table.dials[DM].inbox) == len(t.rolled) == 3
    assert t.writes == len(ROSTER) * SIZE // BLOCK
    assert t.hashed == len(ROSTER) * SIZE
    t.db.close()


def flapping(root):
    t = Encounter(root, 16)
    t.ask()
    for _ in ROSTER:
        t.step()
    for p in ROSTER:
        t.roll(p)
    for i in range(128):
        p = "Orphen"
        t.online.remove(p)
        t.step()  # Reachable controls and artwork can still advance.
        t.reconnect(p)
        event = t.step()
        if i == 0:
            assert event[0] == "reply"
        rev, durable, _ = t.cursor(p)
        cursor = durable + len(t.pending[p])
        cost = (t.hashed, t.writes)
        for r, off in [(rev, cursor - 16), (rev, cursor + 16), (b"old", cursor)]:
            assert t.receive_chunk(p, r, off, bytes(16)) == cursor
        assert cost == (t.hashed, t.writes)
    while t.step() is not None:
        pass
    assert t.writes == 27 and t.hashed == 13824
    assert len(t.table.dials[DM].replies) == 3
    assert all(t.stored(p) == (t.revisions[p], t.images[p], 1) for p in ROSTER)
    t.db.close()


if __name__ == "__main__":
    for lost in (*ROSTER, DM):
        for chunk in (16, 128):
            for before_prompt in (False, True):
                with TemporaryDirectory() as folder:
                    replay(Path(folder), lost, chunk, before_prompt)
    with TemporaryDirectory() as folder:
        flapping(Path(folder))
    with TemporaryDirectory() as folder:
        t = Encounter(Path(folder), 128)
        t.images["Orphen"] = bytes(SIZE)  # Same advertised hash, damaged content.
        while t.step() is not None:
            pass
        assert ("Orphen", t.revisions["Orphen"]) in t.rejected
        assert not t.cursor("Orphen")[2]
        t.ask()
        for _ in ROSTER:
            assert t.step()[0] == "ask"
        for p in ROSTER:
            t.roll(p)
        for _ in ROSTER:
            assert t.step()[0] == "reply"
        assert t.step() is None
        t.db.close()
    print("Corrupt portrait quarantined; all three initiative rolls delivered.")
    print("128 reconnects and 384 invalid chunks: 13824 bytes hashed, 27 block commits, three results.")
    print("16 interruption scenarios passed: pending controls first, exact resume at byte 2304,")
    print("three verified thumbnails and initiative Orphen 19, Vesper 16, Ember 12.")
