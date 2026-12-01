"""Executable invitation UX model. Radio discovery and bond checks are simulated."""
from dataclasses import dataclass, replace
from itertools import permutations, product
import json
from pathlib import Path
from secrets import token_hex
from tempfile import TemporaryDirectory


@dataclass(frozen=True)
class Host:
    board: int
    party_id: int
    name: str
    party_name: str
    dial_code: str

    @property
    def key(self):
        return (self.board, self.party_id)

    def discover(self, guest, now):
        return guest.token if now < guest.until else None

    def caption(self):
        return f"{self.name} invites you to {self.party_name} · host dial {self.dial_code}"


class Guest:
    def __init__(self, path):
        self.path = path
        self.saved = json.loads(path.read_text()) if path.exists() else {"memberships": [], "active": None}
        self.close()
        self.online = None
        self.cursor = self.saved["active"]
        self.review = None

    def close(self):
        self.until = 0
        self.token = None
        self.inbox = {}
        self.dismissed = set()

    def open(self, now):
        self.close()
        self.until = now + 60
        self.token = token_hex(8)

    def invites(self, now):
        if now >= self.until:
            self.close()
        return tuple(self.inbox.values())

    def invite(self, now, token, host):
        self.invites(now)
        if (token is not None and token == self.token and host.key not in self.dismissed
                and len(self.inbox) < 2):
            self.inbox.setdefault(host.key, host)

    def decline(self, now, host):
        if host in self.invites(now):
            del self.inbox[host.key]
            self.dismissed.add(host.key)

    def finish(self, now, selected, responding_host, bonded, match, mine, theirs):
        if (selected not in self.invites(now) or selected.key != responding_host.key
                or not all((bonded, match, mine, theirs))):
            return False
        key = list(selected.key)
        if key not in self.saved["memberships"]:
            self.saved["memberships"].append(key)
        if self.saved["active"] is None:
            self.activate(key)
        else:
            self.persist()
        self.close()
        return True

    def activate(self, key):
        self.saved["active"] = key
        self.persist()
        self.online = None
        self.cancel_switch()

    def persist(self):
        tmp = self.path.with_suffix(".tmp")
        tmp.write_text(json.dumps(self.saved))
        tmp.replace(self.path)

    def turn(self, steps):
        members = self.saved["memberships"]
        if members and self.review is None:
            self.cursor = members[(members.index(self.cursor) + steps) % len(members)]

    def review_switch(self):
        if self.cursor in self.saved["memberships"] and self.cursor != self.saved["active"]:
            self.review = self.cursor

    def cancel_switch(self):
        self.review = None
        self.cursor = self.saved["active"]

    def confirm_switch(self, key):
        if self.review is None or list(key) != self.review:
            return False
        self.activate(self.review)
        return True

    def reconnect(self, host, authenticated):
        key = list(host.key)
        if authenticated and key == self.saved["active"] and key in self.saved["memberships"]:
            self.online = host.key
            return True
        return False


def scenario(path, first, second, wanted, reconnect_order):
    g = Guest(path)
    assert first.discover(g, 1) is None
    g.open(10)
    token = first.discover(g, 11)
    assert token and second.discover(g, 11) == token
    for host in (first, first, second):
        g.invite(12, token, host)
    cards = g.invites(13)
    assert cards == (first, second) and cards[0].caption() != cards[1].caption()
    wrong = next(h for h in cards if h != wanted)
    assert not g.finish(14, wanted, wrong, True, True, True, True)
    g.decline(15, wrong)
    g.invite(16, token, wrong)  # Late repeat from the declined host.
    assert g.invites(17) == (wanted,) and g.saved["active"] is None
    for flags in ((False, True, True, True), (True, False, True, True),
                  (True, True, False, True), (True, True, True, False)):
        assert not g.finish(18, wanted, wanted, *flags)
    assert g.finish(19, wanted, wanted, True, True, True, True)
    g = Guest(path)  # New process state from the saved file; both hosts still nearby.
    assert g.saved == {"memberships": [list(wanted.key)], "active": list(wanted.key)}
    assert g.online is None and wanted.discover(g, 20) is None
    assert not g.reconnect(wanted, False)
    assert not g.reconnect(replace(wanted, party_id=999), True)
    assert not g.reconnect(replace(wanted, board=999), True)
    for host in reconnect_order:
        assert g.reconnect(host, True) == (host == wanted)
    assert g.online == wanted.key
    g.open(30)
    g.invite(31, token, wrong)
    assert not g.invites(31)
    g.invite(32, g.token, wrong)
    assert not g.finish(90, wrong, wrong, True, True, True, True)
    g.open(100)
    cancelled = g.token
    g.close()
    g.invite(101, cancelled, wrong)
    assert not g.invites(101)
    assert Guest(path).saved["active"] == list(wanted.key)


if __name__ == "__main__":
    cases = 0
    for same_labels in (False, True):
        hosts = (Host(101, 8, "Birch", "Tides", "38"),
                 Host(102, 9, "Birch" if same_labels else "Ember",
                      "Tides" if same_labels else "Lanterns", "74"))
        for arrival, wanted, returning in product(permutations(hosts), hosts, permutations(hosts)):
            with TemporaryDirectory() as root:
                scenario(Path(root) / "orphen.json", *arrival, wanted, returning)
            cases += 1
    print(f"{cases} two-host scenarios passed, including identical display names and cold reload.")
