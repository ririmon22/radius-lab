#!/usr/bin/env python3
"""Summarize the lab's Ethernet/IPv4 captures without printing attribute values."""
import argparse
from collections import Counter
from pathlib import Path
import struct


def frames(path):
    with path.open("rb") as stream:
        header = stream.read(24)
        endian = {b"\xd4\xc3\xb2\xa1": "<", b"\xa1\xb2\xc3\xd4": ">"}.get(header[:4])
        if not endian or len(header) != 24 or struct.unpack_from(endian + "I", header, 20)[0] != 1:
            raise ValueError(f"Expected Ethernet pcap: {path}")
        while head := stream.read(16):
            if len(head) != 16:
                raise ValueError("Incomplete frame header")
            size = struct.unpack_from(endian + "I", head, 8)[0]
            if size > 65535:
                raise ValueError("Unexpected Ethernet frame size")
            frame = stream.read(size)
            if len(frame) != size:
                raise ValueError("Incomplete frame")
            yield frame


def eap_packet(packet):
    if len(packet) < 4 or len(packet) != int.from_bytes(packet[2:4], "big"):
        raise ValueError("Invalid EAP length")
    return packet


def access(path, skip):
    packets = Counter()
    seen = 0
    logoffs = 0
    for frame in frames(path):
        if frame[12:14] != b"\x88\x8e":
            continue
        seen += 1
        if seen <= skip:
            continue
        if frame[15] == 0:
            length = int.from_bytes(frame[16:18], "big")
            packets[eap_packet(frame[18:18 + length])] += 1
        elif frame[15] == 2:
            logoffs += 1
    if seen < skip:
        raise ValueError("Access capture shorter than baseline")
    return packets, logoffs


def attrs(data):
    entries = {}
    while data:
        if len(data) < 2 or not 2 <= data[1] <= len(data):
            raise ValueError("Invalid RADIUS attribute length")
        length = data[1]
        entries.setdefault(data[0], []).append(data[2:length])
        data = data[length:]
    return entries


def radius(path, skip):
    packets = {"a": Counter(), "b": Counter()}
    results = Counter()
    session_ids = []
    pending = {}
    first_states = []
    seen = 0
    for frame in frames(path):
        if len(frame) < 42 or frame[12:14] != b"\x08\x00" or frame[23] != 17:
            continue
        offset = 14 + (frame[14] & 15) * 4
        source, destination = struct.unpack_from("!HH", frame, offset)
        if 1812 not in (source, destination):
            continue
        seen += 1
        if seen <= skip:
            continue
        udp_length = int.from_bytes(frame[offset + 4:offset + 6], "big")
        data = frame[offset + 8:offset + udp_length]
        if len(data) < 20 or len(data) != int.from_bytes(data[2:4], "big"):
            raise ValueError("Invalid RADIUS length")
        code, identifier = data[:2]
        attributes = attrs(data[20:])
        if len(attributes.get(80, [])) != 1 or len(attributes[80][0]) != 16:
            raise ValueError("Message-Authenticator field missing or wrong length")
        eap = eap_packet(b"".join(attributes.get(79, [])))
        if code == 1:
            nas = attributes.get(32)
            if nas == [b"phase0-lan-a"]:
                side = "a"
            elif nas == [b"phase0-lan-b"]:
                side = "b"
            else:
                raise ValueError("Unknown NAS-Identifier")
            pending[source, identifier] = (side, eap[4:5] == b"\x01")
        else:
            key = (destination, identifier)
            if key not in pending:
                raise ValueError("No matching Access-Request")
            side, first_response = pending.pop(key)
            if first_response and code == 11:
                values = attributes.get(24, [])
                if len(values) != 1:
                    raise ValueError("Initial Access-Challenge missing State")
                first_states.extend(values)
        packets[side][eap] += 1
        results[code, eap[0]] += 1
        if code == 2:
            values = attributes.get(102)
            if values is None:
                continue
            if len(values) != 1 or len(values[0]) != 65 or values[0][0] != 13:
                raise ValueError("Missing or invalid EAP-TLS Session-Id")
            session_ids.extend(values)
    if seen < skip:
        raise ValueError("RADIUS capture shorter than baseline")
    return packets, results, session_ids, first_states


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="local directory containing as.pcap, bs.pcap and sr.pcap")
    parser.add_argument("--skip", nargs=3, type=int, default=[0, 0, 0], metavar=("AS", "BS", "SR"))
    args = parser.parse_args()
    a, a_logoffs = access(args.directory / "as.pcap", args.skip[0])
    b, b_logoffs = access(args.directory / "bs.pcap", args.skip[1])
    backend, pairs, sessions, states = radius(args.directory / "sr.pcap", args.skip[2])
    # Identity requests originate at the NAS, and EAPOL logoffs are local too.
    for side, packets, logoffs in (("a", a, a_logoffs), ("b", b, b_logoffs)):
        forwarded = Counter({packet: count for packet, count in packets.items()
                             if packet[:1] != b"\x01" or packet[4:5] != b"\x01"})
        if backend[side] != forwarded:
            raise SystemExit(f"Access and RADIUS EAP messages differ on {side.upper()}")
        print(f"{side.upper()}: success={sum(n for p, n in packets.items() if p[0] == 3)} "
              f"failure={sum(n for p, n in packets.items() if p[0] == 4)} logoff={logoffs}")
    for (radius_code, eap_code), count in sorted(pairs.items()):
        print(f"RADIUS={radius_code} EAP={eap_code} count={count}")
    print(f"initial_radius_states={len(states)} distinct={len(set(states))}")
    if len(states) != len(set(states)):
        raise SystemExit("Repeated initial RADIUS State")
    print(f"session_ids={len(sessions)} distinct={len(set(sessions))}")
    if len(sessions) != len(set(sessions)):
        raise SystemExit("Repeated Session-Id")


if __name__ == "__main__":
    main()
