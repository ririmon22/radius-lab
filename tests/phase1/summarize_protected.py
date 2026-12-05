#!/usr/bin/env python3
"""Count protocol evidence without printing key material or EAP payloads."""
import argparse
from collections import Counter
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step11"))
from verify_continuity import packets

ENDPOINTS = {bytes.fromhex("025200000101"): "a", bytes.fromhex("025200000201"): "b"}


def mka_parameters(body):
    # Hostap 2.12 ieee802_1x_kay_i.h, Basic and Distributed SAK sets.
    if len(body) < 20:
        return
    size = 4 + (((body[2] & 15) << 8) | body[3])
    while size + 4 <= len(body) - 16:  # Default ICV follows the parameter sets.
        kind = body[size]
        length = ((body[size + 2] & 15) << 8) | body[size + 3]
        end = size + 4 + length
        if end > len(body) - 16:
            return
        yield kind, body[size + 4:end]
        size = (end + 3) & ~3


def summarize(path, since, until=None):
    records = Counter()
    for timestamp, frame in packets(path):
        if timestamp < since or (until is not None and timestamp > until) or len(frame) < 18:
            continue
        role = ENDPOINTS.get(frame[6:12], "switch")
        protocol = frame[12:14]
        if protocol == b"\x88\xe5":
            records[role, "macsec_encrypted" if frame[14] & 8 else "macsec_unencrypted"] += 1
            records[role, f"macsec_an_{frame[14] & 3}"] += 1
        elif protocol == b"\x88\x8e":
            packet_type = frame[15]
            if packet_type != 5:
                records[role, "eapol_auth"] += 1
                continue
            length = int.from_bytes(frame[16:18], "big")
            body = frame[18:18 + length]
            if len(body) < 4:
                continue
            records[role, "mka"] += 1
            if body[2] & 128:
                records[role, "key_server_flag"] += 1
            for kind, value in mka_parameters(body):
                if kind == 1 and value:
                    records[role, "live_peer_list"] += 1
                elif kind == 4 and len(value) >= 28:
                    records[role, "distributed_sak"] += 1
                    number = int.from_bytes(value[:4], "big")
                    records[role, f"distributed_sak_number_{number}"] += 1
    return records


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pcaps", type=Path)
    parser.add_argument("--since-us", type=int, required=True)
    parser.add_argument("--until-us", type=int)
    args = parser.parse_args()
    for link in ("as", "bs", "sr"):
        print(link, sorted(summarize(args.pcaps / f"{link}.pcap", args.since_us, args.until_us).items()))


if __name__ == "__main__":
    main()
