"""Desktop crash/retry specification for one Bless cast and one recipient."""
from itertools import permutations
from pathlib import Path
import sqlite3
from tempfile import TemporaryDirectory


def commit_cast(path, cut):
    db = sqlite3.connect(path)
    try:
        db.execute("begin")
        if db.execute("select 1 from outbox where id=17").fetchone():
            return
        assert db.execute("update caster set slots=slots-1, concentrating=17 where slots>0").rowcount == 1
        if cut == "after cost":
            return
        db.execute("insert into outbox values (17)")
        if cut != "after offer":
            db.commit()
    finally:
        db.close()  # Closing before commit simulates loss of volatile state.


def deliver(path, message, cut=False):
    db = sqlite3.connect(path)
    try:
        if message == "ended":
            db.execute("insert or replace into journal values (17,'ended')")
        else:
            db.execute("insert or ignore into journal values (17,?)", (message,))
        if not cut:
            db.commit()
    finally:
        db.close()


def run():
    cases = 0
    for cut in ("after cost", "after offer", "after commit"):
        for choice in ("accepted", "declined"):
            for events in sorted(set(permutations([choice, choice, "ended"]))):
                for interrupted in range(4):  # 3 = no interrupted receive
                    with TemporaryDirectory() as tmp:
                        a, b = (Path(tmp) / n for n in ("caster.db", "recipient.db"))
                        db = sqlite3.connect(a)
                        db.executescript("create table caster(slots,concentrating); insert into caster values(2,null);"
                                         "create table outbox(id integer primary key);")
                        db.close()
                        db = sqlite3.connect(b)
                        db.execute("create table journal(id integer primary key, decision text)")
                        db.close()
                        commit_cast(a, cut)
                        commit_cast(a, "after commit")
                        with sqlite3.connect(a) as db:
                            assert db.execute("select * from caster").fetchall() == [(1, 17)]
                            assert db.execute("select * from outbox").fetchall() == [(17,)]
                        expected = None
                        for index, event in enumerate(events):
                            if index == interrupted:
                                deliver(b, event, cut=True)
                                with sqlite3.connect(b) as db:
                                    assert db.execute("select decision from journal").fetchone() == expected
                            deliver(b, event)
                            if expected is None or event == "ended":
                                expected = (event,)
                            with sqlite3.connect(b) as db:
                                assert db.execute("select decision from journal").fetchall() == [expected]
                        assert expected == ("ended",)
                        cases += 1
    print(f"{cases} desktop crash, retry and reordered-delivery scenarios passed.")


if __name__ == "__main__":
    run()
