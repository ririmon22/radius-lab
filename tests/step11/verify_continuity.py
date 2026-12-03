#!/usr/bin/env python3
"""Summarize sequenced UDP delivery using the Switch's filter-dump clock."""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re
from statistics import median
import struct

MARKER = re.compile(rb"S11/([a-zA-Z0-9]+)/([abf])/([0-9]+)!")
TERMINAL_ESCAPE = re.compile(r"\x1b\[[0-?]*[ -/]*[@-~]")
SENDER_LINK = {b"a": "as", b"b": "bs"}


def packets(path):
    with path.open("rb") as capture:
        header = capture.read(24)
        endian = {b"\xd4\xc3\xb2\xa1": "<", b"\xa1\xb2\xc3\xd4": ">"}[header[:4]]
        while item := capture.read(16):
            sec, usec, length, _ = struct.unpack(endian + "IIII", item)
            frame = capture.read(length)
            if len(frame) != length:
                raise ValueError("Incomplete capture record")
            yield sec * 1_000_000 + usec, frame


def session_timeout(payload):
    if len(payload) < 20 or payload[0] != 2:
        return None
    attributes = payload[20:int.from_bytes(payload[2:4], "big")]
    while len(attributes) >= 2 and 2 <= attributes[1] <= len(attributes):
        kind, length = attributes[:2]
        if kind == 27 and length == 6:
            return int.from_bytes(attributes[2:6], "big")
        attributes = attributes[length:]
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("labels", nargs="+")
    args = parser.parse_args()
    frames = defaultdict(dict)
    accepts = []
    logoffs = defaultdict(list)
    for link in ("as", "bs", "sr"):
        for when, frame in packets(args.run / "switch" / f"{link}.pcap"):
            if frame[12:14] == b"\x88\x8e" and frame[15:16] == b"\x02":
                logoffs[link].append(when)
            if len(frame) < 42 or frame[12:14] != b"\x08\x00" or frame[23] != 17:
                continue
            udp = 14 + (frame[14] & 15) * 4
            if len(frame) < udp + 8:
                continue
            src, dst, size = struct.unpack_from("!HHH", frame, udp)
            payload = frame[udp + 8:udp + size]
            if link == "sr" and src == 1812 and session_timeout(payload) == 300:
                accepts.append(when)
            marker = MARKER.fullmatch(payload) if dst == 40000 else None
            if marker:
                label, sender, sequence = marker.groups()
                frames[label, sender, link][int(sequence)] = when
    for label in args.labels:
        trial = json.loads((args.run / f"step11-{label}.json").read_text())
        if not trial.get("cleanup"):
            raise ValueError(f"{label}: cleanup was not verified")
        dump = next(line for line in trial["after_fault"]["output"].splitlines()
                    if line.startswith('{"nftables"'))
        permission = next(item["set"] for item in json.loads(dump)["nftables"]
                          if "set" in item and item["set"]["name"] == "permission")
        if permission.get("elem"):
            raise ValueError(f"{label}: kernel permission remains after fault")
        key = label.encode()
        fault = frames[key, b"f", "bs"]
        for sender, origin in SENDER_LINK.items():
            remote = "bs" if origin == "as" else "as"
            sent, received = frames[key, sender, origin], frames[key, sender, remote]
            if frames[key, sender, "sr"]:
                raise ValueError(f"{label}/{sender.decode()}: marker in RADIUS capture")
            if not sent or not received or not received.keys() <= sent.keys():
                raise ValueError(f"{label}/{sender.decode()}: missing positive control or capture mismatch")
            last = max(received)
            subsequent = [seq for seq in sent if seq > last]
            if not subsequent:
                raise ValueError(f"{label}/{sender.decode()}: missing negative observation window")
            tail = (max(sent.values()) - received[last]) / 1e6
            arrivals = sorted(sent.values())
            interval = median((b - a) / 1000 for a, b in zip(arrivals, arrivals[1:]))
            peer = "b" if sender == b"a" else "a"
            endpoint_output = TERMINAL_ESCAPE.sub("", trial["stream_" + peer]["output"])
            endpoint = next(line for line in endpoint_output.splitlines()
                            if line.startswith('{"sent":'))
            peer_result = json.loads(endpoint)
            if not 0 < peer_result["received"] <= len(received) or peer_result["last_seq"] != last:
                raise ValueError(f"{label}/{sender.decode()}: peer input/capture mismatch")
            print(f"{label}/{sender.decode()}: ingress={len(sent)}, egress={len(received)}, "
                  f"peer_received={peer_result['received']}, last_seq={last}, "
                  f"ingress_after_last={len(subsequent)}, tail_s={tail:.3f}, "
                  f"median_ingress_interval_ms={interval:.3f}")
            if 0 in fault and 1 in fault:
                low = (received[last] - fault[1]) / 1e6
                high = (received[last] - fault[0]) / 1e6
                print(f"  last_delivery_relative_to_fault_s=[{low:.3f}, {high:.3f}]")
            if 2 in fault:
                resumed_inputs = sum(ts > fault[2] for ts in sent.values())
                resumed_outputs = sum(ts > fault[2] for ts in received.values())
                if not resumed_inputs or resumed_outputs:
                    raise ValueError(f"{label}/{sender.decode()}: unexpected post-reconnect delivery")
                print(f"  ingress_after_reconnect={resumed_inputs}, egress_after_reconnect={resumed_outputs}")
            earlier = [ts for ts in accepts if ts < min(sent.values())]
            if len(earlier) >= 2:
                age = (received[last] - earlier[-2]) / 1e6
                if 0 <= age <= 330:
                    print(f"  seconds_from_first_of_two_preceding_timeout_300_accepts={age:.3f}")
            seen_logoffs = [ts for ts in logoffs[origin] if min(sent.values()) <= ts <= max(sent.values())]
            print(f"  eapol_logoffs_on_origin_during_stream={len(seen_logoffs)}")


if __name__ == "__main__":
    main()
