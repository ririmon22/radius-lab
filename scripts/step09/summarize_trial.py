#!/usr/bin/env python3
"""Join nft counter snapshots with the marker frames observed on the lab links."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step08"))
from correlate_capture import frames

MARKER = re.compile(rb"RLAB09-([a-zA-Z0-9]+)-([ab])-([a-z]+)!")


def counters(snapshot):
    line = next(line for line in snapshot["output"].splitlines() if line.startswith('{"nftables"'))
    return {item["counter"]["name"]: item["counter"]["packets"]
            for item in json.loads(line)["nftables"] if "counter" in item}


def probe_frame(frame):
    kind = frame[12:14]
    offset = 14
    if kind == b"\x81\x00":
        kind = frame[16:18]
        offset = 18
    if kind == b"\x08\x00":
        # Exclude ICMP unreachable replies quoting the original UDP marker.
        return frame[offset + 9:offset + 10] == b"\x11"
    if kind == b"\x86\xdd":
        return frame[offset + 6:offset + 7] == b"\x3a"
    return kind == b"\x08\x06"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("captures", type=Path)
    parser.add_argument("trial_prefix")
    args = parser.parse_args()
    result = json.loads(args.evidence.read_text())
    capture = {}
    for link in ("as", "bs", "sr"):
        capture[link] = Counter(match.groups() for frame in frames(args.captures / f"{link}.pcap")
                                if probe_frame(frame)
                                for match in MARKER.finditer(frame))
    failed = False
    for label, case in result["cases"].items():
        if "after" not in case:
            failed = True
            continue
        token = (args.trial_prefix + label).encode()
        before, after = counters(case["before"]), counters(case["after"])
        delta = {name: after[name] - before[name] for name in before}
        admitted = case["gate"]["applied"]
        totals = Counter()
        for link, markers in capture.items():
            for (scenario, sender, _), count in markers.items():
                if scenario != token:
                    continue
                group = ("management" if link == "sr" else
                         "ingress" if link[0].encode() == sender else "egress")
                totals[group] += count
        expected = 16 if label.endswith("bypass") else 2
        match = totals["egress"] == (expected if admitted else 0) and totals["management"] == 0
        match &= totals["ingress"] == expected or label == "linkdown"
        if admitted:
            match &= delta["allow_a_b"] > 0 and delta["allow_b_a"] > 0
        else:
            match &= delta["allow_a_b"] == 0 and delta["allow_b_a"] == 0
        print(json.dumps({"case": label, "capture": dict(totals), "counter_delta": delta,
                          "pass": match}, ensure_ascii=False))
        failed |= not match
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
