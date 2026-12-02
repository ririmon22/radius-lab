#!/usr/bin/env python3
"""Measure clocks via the serial channel and optionally correct only the lab guests."""
import argparse
from contextlib import ExitStack
import json
import os
from pathlib import Path
import time

from lab import NODES, exclusive_json, run_path
from verify import Console, measure_clock


def bounds(offsets):
    smallest = min(sample["min_ms"] for sample in offsets.values())
    largest = max(sample["max_ms"] for sample in offsets.values())
    return {"pairwise_upper_ms": largest - smallest,
            "host_upper_ms": max(abs(smallest), abs(largest))}


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("output", type=run_path)
    parser.add_argument("--correct-guests", action="store_true")
    args = parser.parse_args()
    if args.output.exists():
        raise FileExistsError(args.output)
    run = args.run
    runtime = Path(json.loads((run / "runtime.json").read_text()))
    with ExitStack() as stack:
        peers = {}
        for name in NODES:
            peer = Console(runtime / f"{name}.serial")
            stack.callback(peer.close)
            peer.login(run / name / "console-password")
            peers[name] = peer
        before = {name: measure_clock(peer) for name, peer in peers.items()}
        result = {"before": before, "before_bounds": bounds(before), "corrected": []}
        if args.correct_guests and max(result["before_bounds"].values()) > 100:
            for name, peer in peers.items():
                seconds, nanoseconds = divmod(time.time_ns(), 10**9)
                peer.command(f"sudo -n date -u -s '@{seconds}.{nanoseconds:09d}'", expected=0)
                result["corrected"].append(name)
        after = {name: measure_clock(peer) for name, peer in peers.items()}
        result.update(after=after, after_bounds=bounds(after))
        time.sleep(5)
        later = {name: measure_clock(peer) for name, peer in peers.items()}
        result.update(after_5s=later, after_5s_bounds=bounds(later))
        for peer in peers.values():
            peer.send("exit")
    exclusive_json(args.output, result)
    print(json.dumps({key: value for key, value in result.items() if key.endswith("bounds")},
                     indent=2))


if __name__ == "__main__":
    main()
