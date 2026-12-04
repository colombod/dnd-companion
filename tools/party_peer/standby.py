"""Prepare a standing successor and use the saved table seat on a private network."""
import argparse
import json
import os
from pathlib import Path
import struct
import tempfile

from succession import puck, vote_after_loss


def save_checkpoint(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
        stream.write(data)
        stream.flush()
        os.fsync(stream.fileno())
    os.replace(stream.name, path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ticket", type=Path, required=True)
    actions = parser.add_subparsers(dest="action", required=True)
    arm = actions.add_parser("prepare")
    for name in ("candidate", "turn", "actor", "request"):
        arm.add_argument("--"+name, required=True, type=int)
    for name in ("replicate", "vote"):
        cmd = actions.add_parser(name)
        cmd.add_argument("--checkpoint", required=True, type=Path)
        if name == "vote":
            cmd.add_argument("--successor", required=True)
            cmd.add_argument("--port", type=int, default=45872)
    args = parser.parse_args()
    os.umask(0o077)
    seat = json.loads(args.ticket.read_text())
    if args.action == "prepare":
        puck(seat, 1, struct.pack("!4I", args.candidate, args.turn, args.actor, args.request))
    elif args.action == "replicate":
        save_checkpoint(args.checkpoint, puck(seat, 2))
    else:
        count = vote_after_loss(seat, args.checkpoint.read_bytes(),
                               args.checkpoint.with_suffix(".voter.sqlite"), (args.successor, args.port))
        print(f"{count} of 8 seats approved")


if __name__ == "__main__":
    main()
