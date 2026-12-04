from pathlib import Path
import tempfile
import unittest

from private_save import Ledger


class SaveRegression(unittest.TestCase):
    def test_restart_before_ack_keeps_first_roll_and_rejects_conflicting_replay(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"dm.sqlite3"
            public=(2,13,2)
            for actor,adjustment in [(10,-4),(11,3)]:
                client=Ledger(path)
                ident=client.prepare(dict(group="fixture",player=actor),1,14,adjustment)
                expected=(15+adjustment,14)
                self.assertEqual(client.receive(ident,public),(True,*expected))
                client.db.close()
                recovered=Ledger(path)
                self.assertEqual(recovered.receive(ident,public),(False,*expected))
                with self.assertRaises(ValueError):recovered.receive(ident,(2,14,2))
                recovered.db.close()
