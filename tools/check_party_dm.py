"""Replay a guest DM's requests through a separate player-hosted relay."""
import json
from dataclasses import dataclass, field

HOST, DM = "Ember", "Mira"
PLAYERS = (HOST, "Orphen", "Vesper", "Igrisbaldo")
SAVERS = ("Orphen", "Vesper")
# Synthetic (die, sheet bonus) fixtures, intentionally outside initiative order.
INIT = dict(zip(PLAYERS, [(10, 2), (16, 3), (14, 2), (7, 1)]))
SAVE = {"Orphen": (9, 2), "Vesper": (12, 1)}


@dataclass
class Dial:
    inbox: list = field(default_factory=list)
    prompts: dict = field(default_factory=dict)
    replies: dict = field(default_factory=dict)

    def receive(self, wire):
        self.inbox.append(wire)
        msg = json.loads(wire)
        key = (msg["request"], msg["player"])
        if msg["type"] == "ask":
            self.prompts[key] = msg["roll"]
        else:
            self.replies.setdefault(key, msg["total"])


class Table:
    def __init__(self):
        self.dials = {name: Dial() for name in (*PLAYERS, DM)}
        self.relay = []

    def send(self, sender, message):
        # The host sees the complete frame even when it is not the addressee.
        wire = json.dumps(message, sort_keys=True).encode()
        self.relay.append((sender, wire))
        incoming = json.loads(wire)
        player = incoming["player"]
        if player not in PLAYERS:
            raise ValueError("Unknown player")
        if incoming["type"] == "ask" and sender == DM:
            destination = player
        elif incoming["type"] == "reply" and sender == player:
            destination = DM
        else:
            raise ValueError("Unexpected sender or message type")
        self.dials[destination].receive(wire)

    def ask(self, request, roll, targets, fixture):
        for player in targets:
            self.send(DM, dict(type="ask", request=request, roll=roll, player=player))
        for player in reversed(PLAYERS):
            dial = self.dials[player]
            key = (request, player)
            if key in dial.prompts:
                assert dial.prompts[key] == roll
                total = sum(fixture[player])
                dial.replies[key] = total
                self.send(player, dict(type="reply", request=request, player=player, total=total))
        return {p: t for (req, p), t in self.dials[DM].replies.items() if req == request}


def run(dc, adjustment):
    table = Table()
    scores = table.ask(1, "Initiative", PLAYERS, INIT)
    order = sorted(scores.items(), key=lambda pair: -pair[1])
    assert order == [("Orphen", 19), ("Vesper", 16), ("Ember", 12), ("Igrisbaldo", 8)]
    scores = table.ask(2, "Dexterity save", SAVERS, SAVE)
    assert scores == {"Orphen": 11, "Vesper": 13}
    for player in PLAYERS:
        dial = table.dials[player]
        expected = {1, 2} if player in SAVERS else {1}
        assert set(dial.prompts) == set(dial.replies) == {(n, player) for n in expected}
        assert len(dial.inbox) == len(expected)
    # Inspect every byte-bearing channel plus the simulated non-DM application state.
    for _, wire in table.relay:
        frame = json.loads(wire)
        field = "roll" if frame["type"] == "ask" else "total"
        assert set(frame) == {"type", "request", "player", field}
    assert len(table.relay) == 12
    public = (table.relay, [table.dials[p] for p in PLAYERS])
    private = {p: total + adjustment >= dc for p, total in scores.items()}
    return public, private, order


if __name__ == "__main__":
    baseline, verdicts, order = run(15, 2)
    assert verdicts == {"Orphen": False, "Vesper": True}
    for dc in (10, 15, 20):
        for adjustment in (-4, 0, 2, 5):
            observed, results, _ = run(dc, adjustment)
            assert observed == baseline
            assert results == {p: sum(SAVE[p]) + adjustment >= dc for p in SAVERS}
    print("Guest DM Mira • player host Ember")
    print("Initiative:", " → ".join(f"{p} {v}" for p, v in order))
    print("Dexterity save: Orphen 11, Vesper 13. DM only at DC 15/+2: fail, pass.")
    print("12 DC/modifier combinations: identical relay bytes, player inboxes and player state.")
