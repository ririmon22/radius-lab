#!/usr/bin/env python3
"""Fail-closed STEP 09 guest probe. The kernel owns the three-second lease."""
import argparse
import json
from pathlib import Path
import socket
import secrets
import subprocess
import time

PORTS = (("lan-a", "02:52:00:00:01:01"), ("lan-b", "02:52:00:00:02:01"))
FLUSH = 'flush set bridge rlab09 authorized_ports\n'
OPEN = 'add element bridge rlab09 authorized_ports { "lan-a" . "lan-b", "lan-b" . "lan-a" }\n'


def observed_authorized(control, port, station):
    if (Path("/sys/class/net") / port / "carrier").read_text().strip() != "1":
        return False
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as peer:
        peer.bind(b"\0")
        peer.settimeout(0.09)
        peer.connect(str(control / port))
        peer.sendall(f"STA {station}".encode())
        response = peer.recv(8192).decode()
    return any(line.startswith("flags=") and "[AUTHORIZED]" in line
               for line in response.splitlines())


def update(nft, allow):
    subprocess.run([nft, "-f", "-"], input=FLUSH + (OPEN if allow else ""),
                   text=True, check=True, timeout=0.5)


def state_file(work, value):
    path = work / "state.new"
    path.write_text(json.dumps(value) + "\n")
    path.replace(work / "state.json")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("control", type=Path)
    parser.add_argument("nft")
    config = parser.parse_args()
    epoch = secrets.token_hex(8)
    generation = 0
    previous = None
    last = None
    update(config.nft, False)
    while True:
        try:
            authorized = [observed_authorized(config.control, *port) for port in PORTS]
            healthy = True
        except (OSError, UnicodeError):
            authorized, healthy = [False, False], False
        key = (authorized, healthy)
        if key != previous:
            generation += 1
            previous = key
        try:
            permit = json.loads((config.work / "permit.json").read_text())
        except (OSError, ValueError):
            permit = {}
        admitted = permit == {"epoch": epoch, "generation": generation, "allow": True}
        allow = healthy and all(authorized) and admitted
        try:
            # Refresh both directions atomically. On update failure stop refreshing;
            # an already committed lease then expires in the kernel.
            update(config.nft, allow)
        except (OSError, subprocess.SubprocessError):
            state_file(config.work, {"generation": generation, "applied": "unknown"})
            raise
        state = {"epoch": epoch, "generation": generation, "nas_authorized": authorized,
                 "healthy": healthy, "local_admission": admitted, "applied": allow}
        if state != last:
            print(json.dumps(state), flush=True)
            state_file(config.work, state)
            last = state
        time.sleep(0.2)


if __name__ == "__main__":
    main()
