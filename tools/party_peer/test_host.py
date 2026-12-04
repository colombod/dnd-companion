import hashlib
import hmac
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock

from host import GameEndpoint, Roster


class JoinTests(unittest.TestCase):
    def test_saved_host_authenticates_original_member_after_restart(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/"table.sqlite3"
            old = Roster(path, "Lanterns")
            secret = old.admit(7, "dial-A")
            gid = old.group
            old.db.close()
            roster = Roster(path, "Lanterns")
            self.addCleanup(roster.db.close)
            self.assertEqual(roster.group, gid)
            self.assertEqual(roster.admit(7, "dial-A"), secret)
            with self.assertRaises(ValueError):
                roster.admit(7, "other dial")
            endpoint = GameEndpoint(roster)
            endpoint.connection_made(Mock())
            body = b"\x01"+gid+(7).to_bytes(4,"big")+bytes(range(16))
            def signed(key):
                return body+hmac.digest(key, body, hashlib.sha256)
            addr = ("127.0.0.1", 4567)
            endpoint.datagram_received(signed(b"wrong key"),addr)
            endpoint.transport.sendto.assert_not_called()
            endpoint.datagram_received(signed(secret),addr)
            reply = b"\x02"+body[1:]
            endpoint.transport.sendto.assert_called_once_with(reply+hmac.digest(secret,reply,"sha256"),addr)
