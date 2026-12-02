#!/usr/bin/env python3
"""Summarize isolated filter-dump files without publishing packet data."""
import argparse
import json
import subprocess

from lab import sha256, run_path

ENDPOINTS = {
    "as": ("02:52:00:00:01:01", "02:52:00:00:01:02"),
    "bs": ("02:52:00:00:02:01", "02:52:00:00:02:02"),
    "sr": ("02:52:00:00:03:01", "02:52:00:00:03:02"),
}


def packet_count(path, expression):
    output = subprocess.check_output(["tcpdump", "-nn", "-r", str(path), expression],
                                     stderr=subprocess.DEVNULL, text=True)
    return len(output.splitlines())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    args = parser.parse_args()
    counts = {}
    all_macs = sum(ENDPOINTS.values(), ())
    for link, intended in ENDPOINTS.items():
        capture = args.run / "switch" / f"{link}.pcap"
        observed = {mac: packet_count(capture, f"ether src {mac}") for mac in all_macs}
        counts[link] = {"bytes": capture.stat().st_size, "sha256": sha256(capture),
                        "all": packet_count(capture, ""),
                        "intended_source_frames": [observed[mac] for mac in intended],
                        "foreign_source_frames": sum(observed[mac] for mac in all_macs
                                                     if mac not in intended),
                        "icmp_each_source": [packet_count(capture, f"icmp and ether src {mac}")
                                             for mac in intended]}
    print(json.dumps(counts, indent=2))


if __name__ == "__main__":
    main()
