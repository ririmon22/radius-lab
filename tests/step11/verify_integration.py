#!/usr/bin/env python3
"""Verify sanitized STEP 11 traffic outcomes against local capture and nft evidence."""
import argparse
from collections import Counter
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts/step09"))
from summarize_trial import MARKER, frames, probe_frame

CASES = {"onlyb": False, "outage": False, "beforeauth": False, "recovered": True}
LINK = {"a": "as", "b": "bs"}


def capture_counts(directory, labels):
    valid = {(label + case).encode() for label in labels for case in CASES}
    counts = Counter()
    for link in ("as", "bs", "sr"):
        for frame in frames(directory / f"{link}.pcap"):
            if not probe_frame(frame):
                continue
            for match in MARKER.finditer(frame):
                label, sender, kind = match.groups()
                if label in valid and kind == b"udp":
                    counts[link, label, sender.decode()] += 1
    return counts


def forward_counters(snapshot):
    line = next(line for line in snapshot["output"].splitlines() if line.startswith('{"nftables"'))
    return [expr["counter"]["packets"]
            for item in json.loads(line)["nftables"]
            if "rule" in item and item["rule"]["chain"] == "forward"
            for expr in item["rule"]["expr"] if "counter" in expr]


def verify_case(label, name, allowed, case, capture):
    token = (label + name).encode()
    expected = "transfer=applied " if allowed else "transfer=closed "
    if expected not in case["status"]:
        raise ValueError(f"{label}/{name}: controller state mismatch")
    before = forward_counters(case["before"])
    after = forward_counters(case["after"])
    if len(before) != 6 or len(after) != 6:
        raise ValueError(f"{label}/{name}: unexpected forward counter count")
    # The first rule in each group of three is ordinary bidirectional forwarding.
    delta = [after[i] - before[i] for i in (0, 3)]
    if not all(value > 0 if allowed else value == 0 for value in delta):
        raise ValueError(f"{label}/{name}: forwarding counter mismatch {delta}")
    for side, link in LINK.items():
        other = LINK["b" if side == "a" else "a"]
        observed = [capture[where, token, side] for where in (link, other, "sr")]
        if observed != [1, int(allowed), 0] or case["endpoints"][side]["ping"]["status"] != int(not allowed):
            raise ValueError(f"{label}/{name}/{side}: packet delivery mismatch {observed}")
    print(f"{label}/{name}: ping A/B={'1/1' if allowed else '0/0'}; forward delta A→B/B→A={delta}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("labels", nargs="+")
    args = parser.parse_args()
    capture = capture_counts(args.run / "switch", args.labels)
    for label in args.labels:
        record = json.loads((args.run / f"step11-{label}.json").read_text())
        if not record["cleanup"]:
            raise ValueError(f"{label}: dedicated trial cleanup did not complete")
        for name, allowed in CASES.items():
            verify_case(label, name, allowed, record["cases"][name], capture)
        for key in ("before_clock", "after_clock"):
            clocks = record[key].values()
            bound = max(clock["max_ms"] for clock in clocks) - min(clock["min_ms"] for clock in clocks)
            print(f"{label}/{key}: pairwise clock upper bound={bound:.1f} ms")


if __name__ == "__main__":
    main()
