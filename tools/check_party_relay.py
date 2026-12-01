"""Guest-cast qualification using the existing four-dial SQLite fixture."""
from itertools import combinations
from tempfile import TemporaryDirectory

from check_party_table import BOARD, CAST, PARTY, Dial

HOST = "Ember"
GUESTS = tuple(name for name in BOARD if name != HOST)
FIELDS = "party,actor,cast_id,target,character"


def open_table(root):
    dials = {name: Dial(root, name) for name in BOARD}
    for dial in dials.values():
        with dial.open() as db:
            for table in ("relay_queue", "tracked"):
                db.execute(f"create table if not exists {table} "
                           f"({FIELDS}, primary key ({FIELDS}))")
    return dials


def enqueue(host, authenticated, message):
    party, actor, _, target, _ = message
    if party != PARTY or actor != authenticated or actor not in host.ready:
        return
    with host.open() as db:
        if not db.execute("select 1 from member where party=? and board=?", (party, target)).fetchone():
            return
        db.execute("insert or ignore into relay_queue values (?,?,?,?,?)", message)


def dispatch(host, dials, caster):
    with host.open() as db:
        queued = list(db.execute(f"select {FIELDS} from relay_queue"))
    deliveries = []
    for message in queued:
        party, actor, cast_id, board, character = message
        if actor not in host.ready or (board != BOARD[HOST] and board not in host.ready):
            continue
        with caster.open() as db:
            if actor != BOARD[caster.name] or db.execute("select concentrating from state").fetchone() != (cast_id,):
                continue
        dial = dials[character]
        if (party, board) != (PARTY, BOARD[dial.name]):
            continue
        if dial != host and BOARD[HOST] not in dial.ready:
            continue
        with dial.open() as db:  # All selected players choose Track in this fixture.
            db.execute("insert or ignore into tracked values (?,?,?,?,?)", message)
        deliveries.append(character)
    return deliveries


def connect(host, guest):
    host.reconnect(PARTY, BOARD[guest.name])
    guest.reconnect(PARTY, BOARD[HOST])


def scenario(root, actor, selected):
    dials = open_table(root)
    host, caster = dials[HOST], dials[actor]
    for dial in dials.values():  # Start after join and roster distribution.
        for board in BOARD.values():
            dial.remember(board)
    for name in GUESTS:
        connect(host, dials[name])
    caster.confirm(selected)
    with caster.open() as db:
        offers = [(party, BOARD[actor], cast_id, board, name) for cast_id, party, board, name
                  in db.execute("select * from offer")]
    forged = (PARTY, BOARD[actor], CAST, BOARD[HOST], HOST)
    enqueue(host, BOARD[HOST], forged)
    enqueue(host, BOARD[actor], ("other", *forged[1:]))
    enqueue(host, BOARD[actor], (*forged[:3], 999, HOST))
    with host.open() as db:
        assert db.execute("select count(*) from relay_queue").fetchone() == (0,)
    for offer in offers:
        enqueue(host, BOARD[actor], offer)
    # Host loses power after saving the offers, before forwarding any.
    dials = open_table(root)
    host, caster = dials[HOST], dials[actor]
    assert dispatch(host, dials, caster) == []
    connect(host, caster)
    caster.confirm(selected)  # Guest retries the cast and relay submission.
    for offer in offers:
        enqueue(host, BOARD[actor], offer)
    assert set(dispatch(host, dials, caster)) == set(selected).intersection([HOST])
    for name in reversed(GUESTS):
        connect(host, dials[name])
    for _ in range(2):
        assert sorted(dispatch(host, dials, caster)) == sorted(selected)
    for name, dial in dials.items():
        with dial.open() as db:
            expected_state = (1, CAST) if name == actor else (2, None)
            assert db.execute("select * from state").fetchall() == [expected_state]
            assert db.execute(f"select {FIELDS} from tracked").fetchall() == [
                row for row in offers if row[-1] == name]
    with caster.open() as db:
        db.execute("update state set concentrating=null")
    assert dispatch(host, dials, caster) == []


if __name__ == "__main__":
    cases = 0
    for actor in GUESTS:
        others = tuple(name for name in BOARD if name != actor)
        for count in range(4):
            for selected in combinations(others, count):
                with TemporaryDirectory() as root:
                    scenario(root, actor, selected)
                cases += 1
    print(f"{cases} four-dial guest-cast relay scenarios passed.")
