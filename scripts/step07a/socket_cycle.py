#!/usr/bin/env python3
"""Observe a real A-side socket disconnect and reconnect with Switch still running."""
import argparse
from contextlib import closing
import json
import os
from pathlib import Path
import socket

from lab import cycle, exclusive_json, read_json_line, record_name, resume, run_path
from verify import Console, carrier, ping


def wait_event(stream, event):
    while True:
        message = read_json_line(stream)
        if message.get("event") == event and message.get("data", {}).get("netdev-id") == "as":
            return message


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("record", type=record_name)
    args = parser.parse_args()
    run = args.run
    runtime = Path(json.loads((run / "runtime.json").read_text()))
    with closing(Console(runtime / "switch.serial")) as switch, socket.socket(socket.AF_UNIX) as monitor:
        switch.login(run / "switch/console-password")
        monitor.settimeout(90)
        monitor.connect(str(runtime / "switch.qmp"))
        with monitor.makefile("rwb") as stream:
            read_json_line(stream)
            stream.write(b'{"execute":"qmp_capabilities","id":1}\n')
            stream.flush()
            reply = read_json_line(stream)
            if reply.get("id") != 1 or "return" not in reply:
                raise ValueError("QMP monitor negotiation failed")
            switch.command("sudo ip -4 addr add 198.18.10.1/24 dev lan-a", expected=0)
            try:
                result = {"carrier_before": carrier(switch, "lan-a"),
                          "before": ping(switch, "198.18.10.11", "lan-a", 0)}
                cycle(run, "a", args.record)
                result["disconnect"] = wait_event(stream, "NETDEV_STREAM_DISCONNECTED")
                result["carrier_disconnected"] = carrier(switch, "lan-a")
                result["during"] = ping(switch, "198.18.10.11", "lan-a", 1)
                resume(run, "a", args.record)
                result["reconnect"] = wait_event(stream, "NETDEV_STREAM_CONNECTED")
                with closing(Console(runtime / "a.serial")) as endpoint:
                    endpoint.login(run / "a/console-password")
                    endpoint.command("cloud-init status --wait", expected=0)
                    result["peer_carrier_reconnected"] = carrier(endpoint, "access0")
                    endpoint.send("exit")
                result["carrier_reconnected"] = carrier(switch, "lan-a")
                result["after"] = ping(switch, "198.18.10.11", "lan-a", 0)
                exclusive_json(run / args.record / "socket-cycle.json", result)
                print(f"Switch carrier: {result['carrier_before']} → "
                      f"{result['carrier_disconnected']} → {result['carrier_reconnected']}", flush=True)
            finally:
                switch.command("sudo ip -4 addr del 198.18.10.1/24 dev lan-a", expected=0)
                switch.send("exit")


if __name__ == "__main__":
    main()
