"""Operate one Questwheel table seat over BLE, using the host's native radio."""
import argparse
import asyncio
from dataclasses import dataclass
from enum import IntEnum
import secrets
import sys
import time

SERVICE = "bca2e056-10ca-41df-912d-528000000001"
CHANNEL = "bca2e056-10ca-41df-912d-528000000002"


class Stage(IntEnum):
    CLOSED, WAITING, APPROVE_DM, AWAIT_VOTE, READY, SAVE, RESULT, DECLINED, FAILED = range(9)


@dataclass(frozen=True)
class PublicState:
    stage: Stage
    dm: bool
    request: int
    face: int
    bonus: int
    name: str

    @classmethod
    def decode(cls, frame):
        if not 7 <= len(frame) <= 20 or frame[0] != 1 or frame[2] > 1:
            raise ValueError("Unsupported Questwheel table state")
        return cls(Stage(frame[1]), bool(frame[2]), frame[3], frame[4],
                   int.from_bytes(frame[5:6], "little", signed=True), frame[6:].decode("utf8"))


class Table:
    def __init__(self, client):
        self.client = client
        self.last_frame = None

    async def state(self):
        try:
            raw = bytes(await asyncio.wait_for(self.client.read_gatt_char(CHANNEL), timeout=75))
        except asyncio.TimeoutError as exc:
            raise TimeoutError("Protected read timed out. Reopen the table and check the OS pairing prompt.") from exc
        if raw != self.last_frame:
            print("RX", raw.hex(), flush=True)
            self.last_frame = raw
        return PublicState.decode(raw)

    async def send(self, op, payload):
        frame = bytes([1, op]) + payload
        await self.client.write_gatt_char(CHANNEL, frame, response=True)
        print("TX", frame.hex(), flush=True)

    async def wait(self, stage):
        deadline = time.monotonic() + 120
        while time.monotonic() < deadline:
            state = await self.state()
            if state.stage == stage:
                return state
            if state.stage in {Stage.CLOSED, Stage.DECLINED, Stage.FAILED}:
                raise RuntimeError(f"Table ended: {state.stage.name}")
            await asyncio.sleep(0.25)
        raise TimeoutError(f"Timed out waiting for {stage.name}")


@dataclass
class PendingSave:
    token: bytes
    face_and_bonus: tuple | None = None

    @classmethod
    def new(cls, turn):
        request = secrets.randbelow(255) + 1
        return cls(bytes([request]) + secrets.token_bytes(8) + turn.to_bytes(2, "big"))

    async def collect(self, table):
        await table.send(6, self.token)
        result = await table.wait(Stage.RESULT)
        if result.request != self.token[0] or not 1 <= result.face <= 20:
            raise ValueError("Invalid save reply")
        roll = (result.face, result.bonus)
        if self.face_and_bonus is not None and self.face_and_bonus != roll:
            raise ValueError("Conflicting replay for the same save")
        first = self.face_and_bonus is None
        self.face_and_bonus = roll
        await table.send(5, self.token)
        return first


async def play(table, args):
    initial = await table.state()
    dm = args.role == "dm"
    if initial.stage != Stage.WAITING or initial.dm == dm:
        raise ValueError("Open the opposite role on the dial before joining")
    await table.send(1, bytes([int(dm)]) + args.name.encode("ascii"))
    if not dm:
        pending = await table.wait(Stage.AWAIT_VOTE)
        decision = args.vote or (await asyncio.to_thread(input, f"Approve {pending.name} as DM? [y/N] ")).strip().lower()
        approve = decision in {"approve", "y", "yes"}
        await table.send(2, bytes([approve]))
        if not approve:
            await table.wait(Stage.DECLINED)
            print("DM declined. No save requested.")
            return
    await table.wait(Stage.READY)
    if dm:
        pending = PendingSave.new(args.turn)
        await receive_save(table, pending)
        total = sum(pending.face_and_bonus)
        print(f"DM only: player total {total}, adjustment {args.adjustment:+}, DC {args.dc}, "
              f"{'pass' if total + args.adjustment >= args.dc else 'fail'}")
        await table.send(7, pending.token)
    else:
        requested = await table.wait(Stage.SAVE)
        if not args.roll_when_requested:
            await asyncio.to_thread(input, "Dexterity save requested. Press Enter to roll. ")
        face = secrets.randbelow(20) + 1
        await table.send(4, bytes([requested.request, face, args.save_bonus & 255]))
        result = await table.wait(Stage.RESULT)
        if (result.request, result.face, result.bonus) != (requested.request, face, args.save_bonus):
            raise ValueError("Dial acknowledged a different roll")
        print(f"Player: d20 {face}, save bonus {args.save_bonus:+}, total {face + args.save_bonus}")
    if args.hold:
        await asyncio.sleep(args.hold)


async def receive_save(table, pending):
    from bleak.exc import BleakError
    # Reissue the same request after a lost write response. The dial either
    # starts it once or recognizes the existing context and preserves the die.
    deadline = time.monotonic() + 120
    while True:
        try:
            await table.send(3, pending.token)
            await pending.collect(table)
            return
        except (BleakError, OSError, TimeoutError):
            if table.client.is_connected or time.monotonic() >= deadline:
                raise
            await asyncio.sleep(0.5)
            try:
                await table.client.connect()
            except (BleakError, OSError, TimeoutError):
                if time.monotonic() >= deadline:
                    raise


async def run(args):
    from bleak import BleakClient, BleakScanner
    found = await BleakScanner.discover(timeout=args.scan_seconds, service_uuids=[SERVICE], return_adv=True)
    devices = [entry[0] for entry in found.values()]
    if args.command == "scan":
        for device in devices:
            print(device.address, device.name or "Questwheel")
        print(f"{len(devices)} open table(s)")
        return
    if args.device:
        devices = [d for d in devices if d.address.casefold() == args.device.casefold()]
    if len(devices) != 1:
        raise ValueError(f"Found {len(devices)} matching tables. Use scan, then --device ID.")
    print("Found Questwheel. Connecting…", flush=True)
    async with BleakClient(devices[0], services=[SERVICE], timeout=60, pair=sys.platform != "darwin") as client:
        print("Connected. Pair using the code on the dial if the OS asks.", flush=True)
        await play(Table(client), args)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scan-seconds", type=float, default=5)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("scan")
    seat = commands.add_parser("join")
    seat.add_argument("role", choices=["dm", "player"])
    seat.add_argument("--name", required=True)
    seat.add_argument("--device", help="Identifier from scan on this computer")
    seat.add_argument("--vote", choices=["approve", "decline"], help="Explicit player vote; otherwise prompt")
    seat.add_argument("--roll-when-requested", action="store_true")
    seat.add_argument("--save-bonus", type=int, default=0)
    seat.add_argument("--turn", type=int, choices=range(1, 65536), metavar="1..65535", default=1)
    seat.add_argument("--dc", type=int, default=15)
    seat.add_argument("--adjustment", type=int, default=0)
    seat.add_argument("--hold", type=int, default=0, help="Seconds to keep the result open")
    args = parser.parse_args()
    if args.command == "join" and (not args.name.isascii() or not args.name.isprintable()
                                  or not 1 <= len(args.name) <= 15 or not -128 <= args.save_bonus <= 127):
        parser.error("Use a 1–15 character printable ASCII name and a signed-byte save bonus")
    try:
        asyncio.run(run(args))
    except KeyboardInterrupt:
        return 130
    except Exception as exc:
        detail = str(exc) or type(exc).__name__
        print(f"Questwheel: {detail}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
