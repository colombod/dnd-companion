"""Host a named Questwheel table on a shared LAN and admit a searching dial over BLE."""
import argparse
import asyncio
import hashlib
import hmac
import os
from pathlib import Path
import secrets
import socket
import sqlite3
import struct
import sys
import time

from bleak import BleakClient, BleakScanner
from peer import CHANNEL, SERVICE


SEARCH = "bca2e056-10ca-41df-912d-528000000003"


class Roster:
    def __init__(self, path, name):
        path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(path)
        self.db.executescript("""
            CREATE TABLE IF NOT EXISTS parties(name TEXT PRIMARY KEY, gid BLOB UNIQUE);
            CREATE TABLE IF NOT EXISTS members(gid BLOB, id INTEGER, device TEXT, secret BLOB,
                                               PRIMARY KEY(gid,id));
        """)
        with self.db:
            self.db.execute("INSERT OR IGNORE INTO parties VALUES (?,?)", (name, secrets.token_bytes(8)))
        self.group = self.db.execute("SELECT gid FROM parties WHERE name=?", (name,)).fetchone()[0]

    def key(self, character):
        return self.db.execute("SELECT device,secret FROM members WHERE gid=? AND id=?",
                               (self.group, character)).fetchone()

    def admit(self, character, device):
        row = self.key(character)
        if row:
            if row[0] != device:
                raise ValueError("That character already belongs to another device on this table")
            return row[1]
        key = secrets.token_bytes(32)
        with self.db:
            self.db.execute("INSERT INTO members VALUES (?,?,?,?)", (self.group, character, device, key))
        return key


class GameEndpoint(asyncio.DatagramProtocol):
    def __init__(self, roster):
        self.roster = roster

    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, packet, addr):
        if len(packet) != 61 or packet[:9] != b'\x01' + self.roster.group:
            return
        character = int.from_bytes(packet[9:13], "big")
        member = self.roster.key(character)
        if not member or not hmac.compare_digest(packet[29:], hmac.digest(member[1],packet[:29],"sha256")):
            return
        reply = b'\x02' + packet[1:29]
        self.transport.sendto(reply + hmac.digest(member[1], reply, "sha256"), addr)
        print(f"LAN authenticated character={character} challenge={packet[13:29].hex()}", flush=True)


async def wait_stage(client, stage):
    deadline = time.monotonic() + 75
    while time.monotonic() < deadline:
        raw = bytes(await client.read_gatt_char(CHANNEL))
        if len(raw) >= 7 and raw[:2] == bytes([1,stage]):
            return raw[6:]
        if raw[:2] == bytes([1,0]):
            raise RuntimeError("Search was cancelled")
        await asyncio.sleep(.2)
    raise TimeoutError("Guest did not confirm in time")


async def admission(args, roster):
    name, host = args.party.encode("ascii"), args.host.encode("ascii")
    # Physical transport roles are independent of game roles. Guests advertise
    # while searching; the Mac supplies the listing and hosts the game endpoint.
    peers = await BleakScanner.discover(timeout=3,service_uuids=[SEARCH])
    if args.device:
        peers = [p for p in peers if p.address.lower() == args.device.lower()]
    if len(peers) != 1:
        if peers:
            print("Multiple searching dials; specify --device:", [p.address for p in peers],flush=True)
        return False
    device = peers[0]
    async with BleakClient(device, timeout=30, services=[SERVICE]) as client:
        code = int.from_bytes(roster.group[-2:], "big") % 9000 + 1000
        await client.write_gatt_char(CHANNEL, b'\x01\x20'+roster.group+code.to_bytes(2,"big")
                                     +bytes([len(host)])+host+name,response=True)
        print(f"Listed {args.party} · {args.host} · {code}",flush=True)
        raw = await wait_stage(client,10)
        who, character = raw[:-4].decode(), int.from_bytes(raw[-4:],"big")
        match = secrets.randbelow(900000)+100000
        await client.write_gatt_char(CHANNEL,b'\x01\x21'+roster.group+match.to_bytes(4,"big"),response=True)
        print(f"{who} requests {args.party}. Compare {match//1000:03} {match%1000:03}.",flush=True)
        if args.admit != who:
            if (await asyncio.to_thread(input,"Approve this character? [y/N] ")).lower() != "y":
                return False
        await wait_stage(client,12)
        secret = roster.admit(character, device.address)
        grant=b'\x01\x22'+roster.group+socket.inet_aton(args.address)+struct.pack("!H",args.port)+secret
        await client.write_gatt_char(CHANNEL,grant,response=True)
        print(f"Admission accepted for {who}; waiting for LAN authentication",flush=True)
        return True


async def main(args):
    roster = Roster(args.store,args.party)
    transport,_=await asyncio.get_running_loop().create_datagram_endpoint(
        lambda:GameEndpoint(roster),local_addr=(args.address,args.port))
    print(f"Hosting {args.party} on {args.address}:{args.port}",flush=True)
    try:
        if not args.saved_only:
            while not await admission(args,roster):
                await asyncio.sleep(.5)
        await asyncio.Event().wait()
    finally:
        transport.close()
        roster.db.close()


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--party",default="Lanterns")
    parser.add_argument("--host",default="Mac")
    parser.add_argument("--address",required=True,help="This host's LAN IPv4 address reachable from the dial")
    parser.add_argument("--port",type=int,default=45871)
    parser.add_argument("--store",type=Path,default=Path.home()/".questwheel"/"host.sqlite3")
    parser.add_argument("--device",help="Select one dial when several are searching")
    parser.add_argument("--admit",help="Preapprove this exact character for the current invitation")
    parser.add_argument("--saved-only",action="store_true",help="Serve remembered members without starting Bluetooth")
    args=parser.parse_args()
    for value,limit in ((args.host,12),(args.party,16)):
        if not value.isascii() or not value.isprintable() or not 1<=len(value)<=limit:
            parser.error(f"Use a printable ASCII label of 1–{limit} characters")
    if not 1<=args.port<=65535:parser.error("Invalid port")
    os.umask(0o077)
    try:
        asyncio.run(main(args))
    except KeyboardInterrupt:
        pass
