"""Crash the Waveshare host mid-turn and exercise an elected Mac successor over UDP."""
import argparse
import json
import multiprocessing
import os
from pathlib import Path
import re
import socket
import sqlite3
import struct
import subprocess
import time

from radio_hardware import Dial, associate
from private_save import REQUEST, Ledger, exchange
from succession import SNAP, digest, puck, run_server, token, verify, vote_after_loss

NAMES = ("Ember", "Vesper", "Rowan", "Ash", "Lark", "Briar", "Mira")


def query(endpoint, body):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.settimeout(2)
        sock.connect(endpoint)
        sock.send(body)
        return sock.recv(512)


def ballot(ticket_file, checkpoint_file, endpoint):
    # A fresh process gets exactly one member's seat credentials.
    ticket = json.loads(ticket_file.read_text())
    checkpoint = checkpoint_file.read_bytes()
    return vote_after_loss(ticket, checkpoint, checkpoint_file.with_suffix(".voter.sqlite"), endpoint)


def scenario(args):
    os.umask(0o077)
    args.out.mkdir(mode=0o700)
    def log(message):
        print(message, flush=True)
        with (args.out / "results.txt").open("a") as file:
            print(message, file=file)
    files = dict(zip(NAMES, args.seats, strict=True))
    seats = {name: json.loads(path.read_text()) for name, path in files.items()}
    mira, ember = seats["Mira"], seats["Ember"]
    original = subprocess.check_output(["ipconfig", "getifaddr", args.interface], text=True).strip()
    networks = subprocess.check_output(["networksetup", "-listpreferredwirelessnetworks", args.interface], text=True)
    known = ember["ssid"] in [line.strip() for line in networks.splitlines()[1:]]
    dial = Dial(args.port)
    rom = [args.esptool, "--chip", "esp32s3", "--port", args.port, "--no-stub"]
    held = False
    server = None
    ctx = multiprocessing.get_context("spawn")
    def launch(port):
        read, write = ctx.Pipe(duplex=False)
        proc = ctx.Process(target=run_server, args=(args.out/"ember.sqlite", args.out/"Ember.checkpoint",
                           ember["player"], ("127.0.0.1", port), write, files["Ember"]), daemon=True)
        proc.start()
        if not read.poll(5):
            proc.terminate(); proc.join()
            raise RuntimeError("Successor failed to bind")
        return proc, read.recv()
    try:
        before = dial.wait("build=" + re.escape(args.build))
        assert "active=Orphen " in before and "HOST active=1" in before and "eligible=7" in before
        request = 1 + int(re.search(r"TABLE players=6 request=(\d+) save=(?:0|3)\b", before)[1])
        associate(args, ember)
        turn = 4
        puck(mira, 1, struct.pack("!4I", ember["player"], turn, args.founder, request))
        ledger = Ledger(args.out/"mira.sqlite")
        ident = ledger.prepare(mira, request, 15, -4)
        assert exchange(mira, REQUEST, request) == (1, 0, 0)
        dial.wait(f"request={request} save=1")
        if "dimmed=1" in dial.command("STATUS"):
            dial.tap(180, 45)
        dial.command("TURN 1")
        dial.wait(f"request={request} save=2")
        checkpoints = {}
        for name, seat in seats.items():
            checkpoints[name] = puck(seat, 2)
            (args.out/(name+".checkpoint")).write_bytes(checkpoints[name])
        assert len(set(checkpoints.values())) == 1
        checkpoint = checkpoints["Ember"]
        frame = checkpoint[:SNAP.size]
        fields = SNAP.unpack(frame)
        assert fields[3:8] == (request, ember["player"], turn, args.founder, args.founder)
        log(f"Replicated turn {turn}, Orphen's request {request}, die {fields[8]}, modifier {fields[9]}")
        # Even the nominated member cannot force the puck to step down with
        # four valid seats. Fill the other cells by replaying one endorsement.
        four = [token(seats[name], frame) for name in NAMES[:4]]
        ids = SNAP.unpack(frame)[10:]
        by_id = {seats[name]["player"]:proof for name,proof in zip(NAMES[:4],four)}
        invalid = frame + b"".join(by_id.get(seat, four[0]) for seat in ids)
        try:
            puck(ember, 3, invalid)
        except TimeoutError:
            pass
        else:
            raise AssertionError("Puck accepted a minority certificate")
        assert "SUCCESSION follower=0" in dial.command("STATUS")
        server, endpoint = launch(0)
        os.close(dial.fd)
        dial = None
        held = True
        rom_result = subprocess.check_output(rom+["--after","no-reset","flash-id"], text=True)
        assert args.mac.lower() in rom_result.lower()
        try:
            puck(ember, 2)
        except OSError:
            pass
        else:
            raise AssertionError("Old host still reachable")
        read_result = b"read" + digest(frame)
        with ctx.Pool(1, maxtasksperchild=1) as workers:
            for count, name in enumerate(NAMES[:5], 1):
                vote_args = (files[name], args.out/(name+".checkpoint"), endpoint)
                assert workers.apply(ballot, vote_args) == count
                assert workers.apply(ballot, vote_args) == count
                if count < 5:
                    assert query(endpoint, read_result) == b"waiting"
        cert = query(endpoint, read_result)
        public = verify(mira, checkpoints["Mira"], cert)
        result = (2, *public[8:10])
        assert ledger.receive(ident, result)[0]
        ledger.db.close()
        log("Four distinct votes could not serve the roll; the fifth elected Ember while Orphen remained in ROM")
        server.terminate(); server.join(5)
        server, endpoint = launch(endpoint[1])
        assert query(endpoint, read_result) == cert
        ledger = Ledger(args.out/"mira.sqlite")
        assert not ledger.receive(ident, result)[0]
        ledger.db.close()
        subprocess.run(rom+["--after","hard-reset","flash-id"], check=True, capture_output=True)
        held = False
        time.sleep(4)
        dial = Dial(args.port)
        dial.wait(f"request={request} save=2")
        associate(args, ember)
        state = dial.wait(f"request={request} save=3")
        assert f"SUCCESSION follower=1 leader={ember['player']} turn={turn} actor={args.founder}" in state
        # Restart both authorities again. Ember replays its certificate on its own.
        os.close(dial.fd)
        dial = None
        subprocess.run(rom+["--after","hard-reset","flash-id"], check=True, capture_output=True)
        server.terminate(); server.join(5)
        server, endpoint = launch(endpoint[1])
        time.sleep(4)
        dial = Dial(args.port)
        associate(args, ember)
        state = dial.wait(f"SUCCESSION follower=1 leader={ember['player']} turn={turn} actor={args.founder}")
        assert query(endpoint, read_result) == cert
        try:
            exchange(mira, REQUEST, request + 1)
        except TimeoutError:
            pass
        else:
            raise AssertionError("Displaced host accepted a new game request")
        with sqlite3.connect(args.out/"ember.sqlite") as db:
            assert db.execute("SELECT actor,die,bonus FROM rolls").fetchall() == [(args.founder,*result[1:])]
        assert "HOST active=0" in state and f"request={request} save=3" in state and "active=Orphen count=3" in state
        with sqlite3.connect(args.out/"mira.sqlite") as db:
            assert db.execute("SELECT count(*) FROM saves WHERE die IS NOT NULL").fetchone() == (1,)
        log("Orphen rejoined as player on the same turn. Duplicate votes, restarts and repeated rejoin produced one result on Ember and Mira.")
    finally:
        if server:
            server.terminate(); server.join(5)
        if held:
            subprocess.run(rom+["--after","hard-reset","flash-id"], capture_output=True)
        if dial:
            os.close(dial.fd)
        if not known:
            subprocess.run(["networksetup","-removepreferredwirelessnetwork",args.interface,ember["ssid"]],capture_output=True)
        subprocess.run(["networksetup","-setairportnetwork",args.interface,args.restore_network],capture_output=True,timeout=45)
        for _ in range(30):
            if subprocess.run(["ipconfig","getifaddr",args.interface],capture_output=True,text=True).stdout.strip()==original:
                break
            time.sleep(1)
        else:
            raise RuntimeError("Original Mac network not verified")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ("port","interface","restore-network","build","mac"):
        parser.add_argument("--"+flag, required=True)
    for flag in ("out","associate","esptool"):
        parser.add_argument("--"+flag, required=True, type=Path)
    parser.add_argument("--founder", required=True, type=int)
    parser.add_argument("--seats", nargs=7, required=True, type=Path, metavar="TICKET", help=", ".join(NAMES))
    scenario(parser.parse_args())
