import sqlite3
import tempfile
import unittest
from pathlib import Path

from succession import SNAP, Successor, digest, token, verify


class OpenElectionTests(unittest.TestCase):
    def setUp(self):
        self.work=tempfile.TemporaryDirectory()
        self.addCleanup(self.work.cleanup)
        self.seats=[dict(player=i,group="12"*8,key=("%02x"%i)*32) for i in range(1,8)]

    def term(self,candidate):
        frame=SNAP.pack(bytes.fromhex("12"*8),b"new-term",2,9,candidate,7,8,8,0,0,*range(1,8))
        votes=[token(t,frame) for t in self.seats]
        return frame+ b"".join(digest(v) for v in votes),votes

    def test_every_seat_can_stand_and_a_lost_die_never_appears_by_election(self):
        for candidate in range(1,8):
            checkpoint,votes=self.term(candidate)
            other,foreign=self.term(1+candidate%7)
            path=Path(self.work.name)/str(candidate)
            leader=Successor(path,checkpoint,candidate)
            with self.assertRaises(ValueError):leader.vote(1,foreign[0])
            for seat in range(1,6):leader.vote(seat,votes[seat-1])
            verify(self.seats[-1],checkpoint,leader.certificate())
            with self.assertRaises(ValueError):verify(self.seats[-1],other,leader.certificate())
            leader.db.close()
            restored=Successor(path,checkpoint,candidate)
            self.assertEqual(restored.db.execute("SELECT COUNT(*) FROM rolls").fetchone(),(0,))
            with self.assertRaises(ValueError):restored.accept_roll(restored.frame)
            late=restored.frame[:40]+bytes((15,2))+restored.frame[42:]
            self.assertTrue(restored.accept_roll(late))
            self.assertFalse(restored.accept_roll(late))
            with self.assertRaises(ValueError):restored.accept_roll(late[:40]+bytes((6,2))+late[42:])
            self.assertEqual(restored.db.execute("SELECT die,bonus FROM rolls").fetchall(),[(15,2)])
            restored.db.close()

    def test_private_radio_uses_saved_credentials_and_offers_no_gateway_or_dns(self):
        from recovery_wifi import write_configs
        group="deadbeef01020304"
        ticket=dict(group=group,ssid="Questwheel-DEADBEEF",password="aa"*12)
        dest=Path(self.work.name)/"radio"
        self.assertEqual(write_configs(ticket,dest,"wlan1"),"Questwheel-DEADBEEF-R")
        config=(dest/"hostapd.conf").read_text()
        self.assertIn("channel=6\n",config)
        self.assertIn("wpa_passphrase="+ticket["password"],config)
        self.assertEqual((dest/"hostapd.conf").stat().st_mode & 0o777,0o600)
        dhcp=(dest/"dnsmasq.conf").read_text()
        self.assertIn("dhcp-option=3\n",dhcp)
        self.assertIn("dhcp-option=6\n",dhcp)
