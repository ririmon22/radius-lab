#!/usr/bin/env python3
"""Attach a human-operated serial terminal. Ctrl-] detaches locally."""
import argparse
import json
import os
from pathlib import Path
import select
import socket
import sys
import termios
import tty

from lab import NODES, run_path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("node", choices=NODES)
    args = parser.parse_args()
    runtime = Path(json.loads((args.run / "runtime.json").read_text()))
    stdin = sys.stdin.fileno()
    stdout = sys.stdout.fileno()
    original = termios.tcgetattr(stdin)
    with socket.socket(socket.AF_UNIX) as peer:
        peer.connect(str(runtime / f"{args.node}.serial"))
        try:
            tty.setraw(stdin)
            while True:
                ready, _, _ = select.select((stdin, peer), (), ())
                if stdin in ready:
                    data = os.read(stdin, 4096)
                    before, detach, _ = data.partition(b"\x1d")
                    if before:
                        peer.sendall(before)
                    if detach or not data:
                        break
                if peer in ready:
                    data = peer.recv(4096)
                    if not data:
                        break
                    view = memoryview(data)
                    while view:
                        view = view[os.write(stdout, view):]
        finally:
            termios.tcsetattr(stdin, termios.TCSADRAIN, original)


if __name__ == "__main__":
    main()
