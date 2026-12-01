"""Switch one guest between two saved hosts with overlapping party rosters."""
from dataclasses import dataclass
from itertools import combinations
from pathlib import Path
from tempfile import TemporaryDirectory

from check_party_invite import Guest, Host

LANTERNS = Host(101, 8, "Ember", "Lanterns", "38")
TIDES = Host(102, 9, "Birch", "Tides", "74")
ORPHEN = 103
VESPER = 104  # Same authenticated board in both parties.
ROSTERS = {LANTERNS.key: {101, ORPHEN, VESPER, 105}, TIDES.key: {102, ORPHEN, VESPER, 106}}


@dataclass(frozen=True)
class Offer:
    party: tuple
    caster: int
    cast: int
    target: int


class Play:
    def __init__(self):
        self.slots = 2
        self.concentration = None
        self.outbox = {}

    def cast(self, guest, host, cast_id, selected):
        key = (host.key, ORPHEN, cast_id)
        if guest.online != host.key or guest.saved["active"] != list(host.key):
            return ()
        if not selected <= ROSTERS[host.key] or len(selected) > 3:
            return ()
        if key not in self.outbox and self.slots:
            self.slots -= 1
            self.concentration = key
            self.outbox[key] = tuple(Offer(*key, target) for target in selected)
        return self.outbox.get(key, ())

    def deliver(self, guest, relay, receiver, receiver_party, offer, receipts):
        if (guest.online == relay.key == offer.party == receiver_party
                and guest.saved["active"] == list(offer.party)
                and offer.target == receiver and receiver in ROSTERS[relay.key]
                and self.concentration == (offer.party, offer.caster, offer.cast)
                and offer in self.outbox[self.concentration]):
            receipts.add(offer)


def join(g, host, now):
    g.open(now)
    g.invite(now + 1, g.token, host)
    assert g.finish(now + 2, host, host, True, True, True, True)


def run(path, source, dest, targets, steps):
    g = Guest(path)
    join(g, source, 1)
    join(g, dest, 10)
    assert g.saved["active"] == list(source.key)
    assert g.reconnect(source, True)
    play = Play()
    pending, = play.cast(g, source, 1, {VESPER})
    g.turn(steps)
    assert g.cursor == list(dest.key) and not g.confirm_switch(dest.key)
    g.review_switch()
    assert not g.confirm_switch(source.key)
    g.turn(1)  # Confirmation stays pinned to the named destination.
    assert g.review == list(dest.key) and g.online == source.key
    g.cancel_switch()
    assert not g.confirm_switch(dest.key) and g.online == source.key
    g.turn(steps)
    g.review_switch()
    g = Guest(path)  # Power loss before the final tap.
    assert g.saved["active"] == list(source.key) and g.review is None
    g.turn(steps)
    g.review_switch()
    assert g.confirm_switch(dest.key) and g.online is None
    g = Guest(path)  # Power loss after the final tap.
    assert set(map(tuple, g.saved["memberships"])) == {source.key, dest.key}
    assert not g.reconnect(source, True) and g.reconnect(dest, True)
    receipts = set()
    for relay in (source, dest):
        for receiver_party in (source.key, dest.key):
            play.deliver(g, relay, VESPER, receiver_party, pending, receipts)
    assert not receipts  # Old but still live, even for the overlapping player.
    assert not play.cast(g, source, 2, {VESPER})
    assert not play.cast(g, dest, 2, {source.board})
    assert play.slots == 1
    offers = play.cast(g, dest, 2, targets)
    assert play.cast(g, dest, 2, targets) == offers and play.slots == 0
    for offer in offers:
        for receiver in ROSTERS[source.key] | ROSTERS[dest.key]:
            play.deliver(g, source, receiver, dest.key, offer, receipts)
            play.deliver(g, dest, receiver, source.key, offer, receipts)
        assert not receipts
    for offer in offers * 2:
        for receiver in ROSTERS[dest.key]:
            play.deliver(g, dest, receiver, dest.key, offer, receipts)
    assert receipts == {Offer(dest.key, ORPHEN, 2, target) for target in targets}


if __name__ == "__main__":
    cases = 0
    for source, dest in ((TIDES, LANTERNS), (LANTERNS, TIDES)):
        allies = sorted(ROSTERS[dest.key] - {ORPHEN})
        for count in range(4):
            for selected in combinations(allies, count):
                for steps in (-1, 1):
                    with TemporaryDirectory() as tmp:
                        run(Path(tmp) / "orphen.json", source, dest, set(selected), steps)
                    cases += 1
    print(f"{cases} campaign-switch scenarios passed.")
