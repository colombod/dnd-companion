"""Single-party fixture. Each operation reopens the relevant simulated puck's store."""
from pathlib import Path
import sqlite3
from tempfile import TemporaryDirectory
from itertools import product

MEMBERS = ("Ember", "Orphen", "Vesper")


def db(root, board):
    return sqlite3.connect(root / board)


def setup(root):
    with db(root, "Ember") as h:
        h.execute("create table host(epoch integer, owner text, request integer)")
        h.execute("insert into host values (0,null,null)")
        h.execute("create table member(name text primary key, profile text not null)")
        h.executemany("insert into member values (?,?)", [(n, n + "-sheet") for n in MEMBERS])
        h.execute("create table ballot(candidate text, req integer, epoch integer, voter text, yes integer, primary key(candidate,req,epoch,voter))")
    for name in ("Mira", "Rowan"):
        with db(root, name) as g:
            g.execute("create table role(state text, request integer, epoch integer)")
            g.execute("insert into role values ('character',0,0)")
            g.execute("create table sheet(hp integer, slots integer)")
            g.execute("insert into sheet values (31,2)")


def request(root, name):
    with db(root, name) as g:
        row = g.execute("""update role set state='waiting',request=request+1
            where state='character' returning request""").fetchone()
        assert row
        return row[0]


def vote(root, name, req, epoch, peer, yes):
    # peer is the authenticated BLE identity. The first decision is final for this proposal.
    with db(root, "Ember") as h:
        h.execute("""insert or ignore into ballot select ?,?,?,name,? from
            (select name from member union select owner from host where owner is not null)
            where name=? and name<>? and exists(select 1 from host where epoch=?)""",
            (name, req, epoch, yes, peer, name, epoch))


def change_roster(root, new_member, profile=None):
    with db(root, "Ember") as h:
        if h.execute("select owner from host").fetchone()[0] is not None:
            return False
        added = h.execute("insert or ignore into member values (?,?)",
                          (new_member, profile or new_member + "-sheet"))
        if not added.rowcount:
            return False
        h.execute("update host set epoch=epoch+1")
        return True


def approve(root, name, req, reviewed_epoch):
    # Atomic admission against the current roster; callers cannot supply the voter list.
    with db(root, "Ember") as h:
        row = h.execute("""update host set epoch=epoch+1,owner=?,request=?
            where epoch=? and owner is null
            and not exists(select 1 from member where name=?)
            and exists(select 1 from member where name<>?)
            and not exists(select 1 from member m where m.name<>? and not exists(
              select 1 from ballot b where b.voter=m.name and b.candidate=? and b.req=?
              and b.epoch=host.epoch and b.yes=1)) returning epoch""",
            (name, req, reviewed_epoch, name, name, name, name, req)).fetchone()
        return row[0] if row else None


def accept(root, name, req, epoch):
    with db(root, name) as g:
        return bool(g.execute("""update role set state='desk',epoch=?
            where state='waiting' and request=?""", (epoch, req)).rowcount)


def leave(root, name):
    with db(root, name) as g:
        g.execute("update role set state='releasing' where state='desk'")


def reconcile_release(root, name, req, epoch):
    with db(root, "Ember") as h:
        h.execute("""update host set owner=null,request=null,epoch=epoch+1
            where owner=? and request=? and epoch=?""", (name, req, epoch))
    with db(root, name) as g:
        g.execute("""update role set state='character' where state='releasing'
            and request=? and epoch=?""", (req, epoch))


def desk_enabled(root, name, authenticated):
    with db(root, name) as g, db(root, "Ember") as h:
        state, req, epoch = g.execute("select * from role").fetchone()
        grant = h.execute("select * from host").fetchone()
        return authenticated and state == "desk" and grant == (epoch, name, req)


def replay(root, replace):
    setup(root)
    req = request(root, "Mira")
    assert not desk_enabled(root, "Mira", True)
    for voter in MEMBERS:
        vote(root, "Mira", req, 0, voter, True)
    grant = approve(root, "Mira", req, 0)
    # Cancellation races a host approval. Clean up the unused exact grant.
    with db(root, "Mira") as g:
        g.execute("update role set state='character' where state='waiting'")
    req2 = request(root, "Mira")
    assert not accept(root, "Mira", req, grant)
    reconcile_release(root, "Mira", req, grant)
    for voter in MEMBERS:
        vote(root, "Mira", req2, grant + 1, voter, True)
    epoch = approve(root, "Mira", req2, grant + 1)
    assert accept(root, "Mira", req2, epoch)
    assert not desk_enabled(root, "Mira", False)
    assert desk_enabled(root, "Mira", True)
    leave(root, "Mira")
    assert not desk_enabled(root, "Mira", True)
    if replace:
        r = request(root, "Rowan")
        assert approve(root, "Rowan", r, epoch) is None
        for voter in MEMBERS:
            vote(root, "Rowan", r, epoch, voter, True)
        assert approve(root, "Rowan", r, epoch) is None
        reconcile_release(root, "Mira", req2, epoch)
        assert approve(root, "Rowan", r, epoch + 1) is None
        for voter in MEMBERS:
            vote(root, "Rowan", r, epoch + 1, voter, True)
        new = approve(root, "Rowan", r, epoch + 1)
        assert accept(root, "Rowan", r, new)
        assert not change_roster(root, "Rowan", "different-sheet")
    for _ in range(2):
        reconcile_release(root, "Mira", req2, epoch)
        assert desk_enabled(root, "Rowan", True) == replace
    with db(root, "Mira") as g:
        assert g.execute("select state from role").fetchone() == ("character",)
        assert g.execute("select * from sheet").fetchall() == [(31, 2)]


if __name__ == "__main__":
    for replace in (False, True):
        with TemporaryDirectory() as root:
            replay(Path(root), replace)
    for votes in product((None, False, True), repeat=len(MEMBERS)):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            setup(root)
            req = request(root, "Mira")
            for voter, yes in zip(MEMBERS, votes):
                if yes is not None:
                    vote(root, "Mira", req, 0, voter, yes)
                    vote(root, "Mira", req, 0, voter, True)
            for outsider in ("Mira", "Stranger"):
                vote(root, "Mira", req, 0, outsider, True)
            assert (approve(root, "Mira", req, 0) is not None) == all(v is True for v in votes)
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        setup(root)
        assert not change_roster(root, "Orphen", "different-sheet")
        with db(root, "Ember") as h:
            assert h.execute("select profile from member where name='Orphen'").fetchone() == ("Orphen-sheet",)
        for voter in MEMBERS:
            vote(root, "Orphen", 1, 0, voter, True)
        assert approve(root, "Orphen", 1, 0) is None
        req = request(root, "Mira")
        for voter in MEMBERS:
            vote(root, "Mira", req, 0, voter, True)
        assert change_roster(root, "Igrisbaldo")
        assert approve(root, "Mira", req, 0) is None
        vote(root, "Mira", req, 1, "Igrisbaldo", True)
        assert approve(root, "Mira", req, 1) is None
        for voter in MEMBERS:
            vote(root, "Mira", req, 1, voter, True)
        assert approve(root, "Mira", req, 1) == 2
        assert not change_roster(root, "Late player")
    print("27 unanimous admission cases, roster change, late join and both replacement replays passed.")
