"""Enroll a Mac player via authenticated BLE and play on the puck's own access point."""
import argparse
import asyncio
import hmac
import ipaddress
import json
import os
from pathlib import Path
import secrets
import socket
import subprocess
import tempfile
import time

from peer import CHANNEL, SERVICE

INVITATION = "bca2e056-10ca-41df-912d-528000000004"
ENDPOINT = ("192.168.48.1", 45871)


def store(path, ticket):
    path.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.NamedTemporaryFile("w", dir=path.parent, delete=False) as file:
        json.dump(ticket, file)
        file.flush()
        os.fsync(file.fileno())
    os.replace(file.name, path)


async def enroll(args):
    from bleak import BleakClient, BleakScanner
    peer = await BleakScanner.find_device_by_filter(
        lambda _, adv: INVITATION in adv.service_uuids, timeout=45)
    if peer is None:
        raise RuntimeError("No inviting puck found")
    async with BleakClient(peer,services=[SERVICE]) as client:
        offer = bytes(await client.read_gatt_char(CHANNEL))
        if offer[:2] != bytes([1,1]) or offer[10:].decode()!=args.party:
            raise ValueError("Selected puck isn't inviting players to this party")
        group = offer[2:10]
        print(f"Found {args.party}. Requesting a seat for {args.name}.",flush=True)
        # Persist the pending identity before asking the host to commit admission.
        if args.ticket.exists():
            ticket=json.loads(args.ticket.read_text())
            if ticket['group']!=group.hex():raise ValueError("Saved invitation belongs to a different table")
        else:
            ticket=dict(group=group.hex(),player=secrets.randbelow(2**32-1)+1,key=secrets.token_hex(32))
            store(args.ticket,ticket)
        identity=ticket['player'].to_bytes(4,"big")
        await client.write_gatt_char(CHANNEL,bytes([1,49 if getattr(args,"dm",False) else 48])+group+identity+bytes.fromhex(ticket['key'])+args.name.encode('ascii'),response=True)
        deadline=time.monotonic()+180
        last_progress=None
        while time.monotonic()<deadline:
            raw=bytes(await client.read_gatt_char(CHANNEL))
            if raw[2:10]!=group:raise ValueError("Campaign changed")
            if raw[:2]==bytes([1,7]):raise PermissionError("DM proposal declined")
            if raw[:2]==bytes([1,8]):raise RuntimeError("Admission was refused")
            if raw[:2]==bytes([1,17]) and len(raw)==12:
                progress=tuple(raw[10:])
                if progress!=last_progress:
                    print(f"Waiting for players: {progress[0]} of {progress[1]} approved",flush=True)
                    last_progress=progress
            if raw[:10]==bytes([1,16])+group and len(raw)==34:
                ticket.update(ssid="Questwheel-"+group[:4].hex().upper(),password=raw[10:].decode())
                store(args.ticket,ticket)
                return ticket
            await asyncio.sleep(.3)
        raise TimeoutError("The host did not approve admission")


def authenticate(ticket):
    prefix=bytes.fromhex(ticket["group"])+ticket["player"].to_bytes(4,"big")+secrets.token_bytes(16)
    key=bytes.fromhex(ticket["key"])
    def frame(direction):
        data=bytes([direction])+prefix
        return data+hmac.digest(key,data,"sha256")
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
        sock.settimeout(1)
        sock.connect(ENDPOINT)
        ip=sock.getsockname()[0]
        if ipaddress.ip_address(ip) not in ipaddress.ip_network("192.168.48.0/24"):
            raise OSError("Waiting for an address from the puck")
        sock.send(frame(1))
        if not hmac.compare_digest(sock.recv(256),frame(2)):raise ValueError("Invalid host authentication")
        print(f"Authenticated player {ticket['player']} from {ip} to {ENDPOINT[0]} over the puck network",flush=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--party",default="Lanterns")
    parser.add_argument("--name",default="Ember")
    parser.add_argument("--dm",action="store_true",help="Request the DM seat, subject to unanimous approval")
    parser.add_argument("--watch",action="store_true",help="Stay at the table and reconnect after the host restarts")
    parser.add_argument("--ticket",required=True,type=Path)
    parser.add_argument("--associate",type=Path,required=True,help="Compiled mac_associate.swift helper")
    args=parser.parse_args()
    if not args.name.isascii() or not args.name.isprintable() or not 1<=len(args.name)<=15:parser.error("Invalid player name")
    ticket=json.loads(args.ticket.read_text()) if args.ticket.exists() else {}
    if "password" not in ticket:ticket=asyncio.run(enroll(args))
    else:print("Reopening saved seat; Bluetooth is unused.",flush=True)
    while True:
        try:
            authenticate(ticket)
        except OSError:
            print("Waiting for the puck network",flush=True)
            result=subprocess.run([str(args.associate.resolve())],input=json.dumps(ticket).encode())
            if result.returncode and not args.watch:raise RuntimeError("Could not join the puck network")
            for _ in range(12):
                try:
                    authenticate(ticket)
                    break
                except OSError:time.sleep(.5)
            else:
                if args.watch:
                    time.sleep(2)
                    continue
                raise RuntimeError("No authenticated response over the puck access point")
        if not args.watch:return
        time.sleep(5)

if __name__=="__main__":
    main()
