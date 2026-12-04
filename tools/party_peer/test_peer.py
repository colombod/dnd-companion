import contextlib
import io
import unittest
from types import SimpleNamespace
from unittest.mock import patch

from peer import PublicState, Stage, play


class RecordedTable:
    def __init__(self, puck_dm):
        self.dm = puck_dm
        self.frames = []

    async def state(self):
        return PublicState(Stage.WAITING, self.dm, 0, 0, 0, "Mira" if self.dm else "Orphen")

    async def send(self, opcode, data):
        self.frames.append(bytes([1, opcode]) + data)

    async def wait(self, stage):
        return PublicState(stage, self.dm, 7, 13, 2, "Mira" if self.dm else "Orphen")


class ProtocolTests(unittest.IsolatedAsyncioTestCase):
    async def exercise(self, role, **overrides):
        table = RecordedTable(role == "player")
        args = dict(role=role, name="Mira" if role == "dm" else "Orphen", hold=0,
                    vote="approve", dc=15, adjustment=0, save_bonus=2, roll_when_requested=True, turn=3)
        args.update(overrides)
        with patch("peer.secrets.randbelow", return_value=6 if role == "dm" else 12), patch("peer.secrets.token_bytes", return_value=bytes(8)):
            with contextlib.redirect_stdout(io.StringIO()) as output:
                await play(table, SimpleNamespace(**args))
        return table.frames, output.getvalue()

    async def test_dm_private_decisions_have_identical_public_bytes(self):
        low, fail = await self.exercise("dm", adjustment=-2)
        high, passed = await self.exercise("dm", adjustment=2)
        self.assertEqual(low, high)
        token = bytes([7]) + bytes(8) + bytes([0, 3])
        self.assertEqual(low, [b"\x01\x01\x01Mira"] + [bytes([1, op]) + token for op in (3, 6, 5, 7)])
        self.assertIn("fail", fail)
        self.assertIn("pass", passed)

    async def test_player_roll_and_decline(self):
        yes, _ = await self.exercise("player")
        no, _ = await self.exercise("player", vote="decline")
        self.assertEqual(yes[1:], [bytes([1, 2, 1]), bytes([1, 4, 7, 13, 2])])
        self.assertEqual(no[1:], [bytes([1, 2, 0])])

    def test_signed_save_bonus(self):
        self.assertEqual(PublicState.decode(bytes([1, 6, 0, 7, 13, 254])+b"Orphen").bonus, -2)
