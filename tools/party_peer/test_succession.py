from hashlib import sha256
from pathlib import Path
import tempfile
import unittest

from succession import SNAP, Successor, token, verify


class Takeover(unittest.TestCase):
    def test_faults_at_each_vote_boundary(self):
        tickets = [dict(player=i, group="aa"*8, key=("%02x"%i)*32) for i in range(1,8)]
        frame = SNAP.pack(bytes.fromhex(tickets[0]["group"]), b"term0002", 7, 31, 1, 4, 8, 8,
                          14, 2, *(t["player"] for t in tickets))
        votes = [token(t,frame) for t in tickets]
        snapshot = frame + b"".join(sha256(v).digest() for v in votes)
        with tempfile.TemporaryDirectory() as work:
            store = Path(work)/"replica"
            for i in range(7):
                leader = Successor(store, snapshot, 1)
                with self.assertRaises(ValueError):
                    leader.vote(i+1, token(tickets[i],frame[:-1]+b"x"))
                with self.assertRaises(ValueError):
                    leader.vote(i+1, votes[(i+1)%7])
                self.assertEqual(leader.vote(i+1,votes[i]),i+1)
                self.assertEqual(leader.vote(i+1,votes[i]),i+1)
                if i < 4:
                    with self.assertRaises(ValueError):
                        leader.certificate()
                    self.assertEqual(leader.db.execute("SELECT count(*) FROM rolls").fetchone()[0],0)
                else:
                    cert = leader.certificate()
                    self.assertEqual(verify(tickets[-1],snapshot,cert)[5],4)
                    with self.assertRaises(ValueError):
                        verify(tickets[-1], snapshot, frame+votes[0]*7)
                    self.assertFalse(leader.accept_roll(frame))
                    with self.assertRaises(ValueError):
                        leader.accept_roll(frame[:-1]+b"x")
                    self.assertEqual(leader.db.execute("SELECT count(*) FROM rolls").fetchone()[0],1)
                leader.db.close()

    def test_all_reordered_seat_certificates_keep_the_offline_founder_in_the_quorum(self):
        ids = [40, 31, 8, 17, 22, 2, 10]
        seats = [dict(player=i, group="ab"*8, key=("%02x"%i)*32) for i in ids]
        frame = SNAP.pack(bytes.fromhex(seats[0]["group"]), b"new-epoc", 3, 14, ids[2], 19, ids[4],
                          99, 20, -2, *ids)
        cells = [token(seat,frame) for seat in seats]
        checkpoint = frame + b"".join(sha256(cell).digest() for cell in cells)
        for mask in range(128):
            cert = frame + b"".join(cell if mask & (1<<i) else bytes(32) for i,cell in enumerate(cells))
            with self.subTest(mask=mask):
                if mask.bit_count() >= 5:
                    self.assertEqual(verify(seats[-1],checkpoint,cert)[5:7], (19,ids[4]))
                else:
                    with self.assertRaises(ValueError):
                        verify(seats[-1],checkpoint,cert)
