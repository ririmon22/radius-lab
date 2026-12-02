#!/usr/bin/env python3
"""Capture read-only host network state and compare configuration across a lab run."""
import argparse
import hashlib
import ipaddress
import json
import os
import subprocess

from lab import exclusive_json, run_path

COMMANDS = {
    "links": ("ip", "-j", "link", "show"),
    "addr": ("ip", "-j", "addr", "show"),
    "routes4": ("ip", "-j", "route", "show", "table", "all"),
    "routes6": ("ip", "-j", "-6", "route", "show", "table", "all"),
    "rules4": ("ip", "-j", "rule", "show"),
    "rules6": ("ip", "-j", "-6", "rule", "show"),
}
FLAGS_OBSERVED = {"LOWER_UP", "DORMANT", "RUNNING"}
VOLATILE = {"valid_life_time", "preferred_life_time", "expires", "operstate"}


def normalize(value):
    if isinstance(value, dict):
        return {key: (sorted(set(item) - FLAGS_OBSERVED) if key == "flags" and
                      isinstance(item, list) and all(isinstance(x, str) for x in item)
                      else normalize(item)) for key, item in value.items() if key not in VOLATILE}
    if isinstance(value, list):
        return sorted((normalize(item) for item in value), key=lambda item: json.dumps(item, sort_keys=True))
    return value


def check_overlap(routes):
    lab = [ipaddress.ip_network(prefix) for prefix in ("198.18.10.0/24", "198.18.20.0/30")]
    overlaps = [route for route in routes if route.get("dst", "default") != "default"
                and any(ipaddress.ip_network(route["dst"], strict=False).overlaps(prefix)
                        for prefix in lab)]
    return len(overlaps)


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=run_path)
    parser.add_argument("tag", choices=("before", "after"))
    args = parser.parse_args()
    snapshot = {key: json.loads(subprocess.check_output(cmd)) for key, cmd in COMMANDS.items()}
    exclusive_json(args.folder / f"network-{args.tag}.json", snapshot)
    if args.tag == "before":
        overlaps = check_overlap(snapshot["routes4"])
        print(f"existing overlapping routes: {overlaps}")
        if overlaps:
            raise ValueError("trial network overlaps existing host routes")
        return
    packed = {key: normalize(value) for key, value in snapshot.items()}
    combined = args.folder / "network-before.json"
    if combined.exists():
        previous = json.loads(combined.read_text())
    else:
        previous = {key: json.loads((args.folder / f"{key}-before.json").read_text())
                    for key in COMMANDS}
    summary = {}
    for key, value in packed.items():
        digest = lambda data: hashlib.sha256(json.dumps(data, sort_keys=True).encode()).hexdigest()
        before, after = digest(normalize(previous[key])), digest(value)
        summary[key] = {"equal": before == after, "before_sha256": before, "after_sha256": after}
    exclusive_json(args.folder / "network-comparison.json", summary)
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
