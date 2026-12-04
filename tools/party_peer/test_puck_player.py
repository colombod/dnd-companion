import asyncio
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, patch

from puck_player import enroll


class Admission(unittest.TestCase):
    def test_exact_offer_and_grant_lengths(self):
        group = bytes(range(8))
        offer = bytes([1,1])+group+b"Lanterns"
        grant = bytes([1,16])+group+b"1"*24

        async def attempt(path, first):
            client = AsyncMock()
            client.__aenter__.return_value = client
            client.read_gatt_char.side_effect = [first, grant]
            args = SimpleNamespace(party="Lanterns", name="Ember", ticket=path)
            with patch("bleak.BleakScanner.find_device_by_filter",AsyncMock(return_value=object())), patch("bleak.BleakClient",return_value=client):
                return await enroll(args)

        with tempfile.TemporaryDirectory() as work:
            path=Path(work)/"player.json"
            with self.assertRaises(ValueError):
                asyncio.run(attempt(path,offer+bytes(6)))
            self.assertFalse(path.exists())
            ticket=asyncio.run(attempt(path,offer))
            self.assertEqual(ticket["ssid"],"Questwheel-00010203")
            self.assertEqual(ticket["password"],"1"*24)
            self.assertEqual(path.stat().st_mode & 0o777,0o600)
