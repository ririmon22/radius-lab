#!/usr/bin/env python3
"""Send small tagged test frames on the local lab NIC only."""
import socket
import struct
import sys

PEER_A = bytes.fromhex("025200000101")
PEER_B = bytes.fromhex("025200000201")
SWITCH_A = bytes.fromhex("025200000102")
SWITCH_B = bytes.fromhex("025200000202")
RADIUS = bytes.fromhex("025200000302")


def checksum(data):
    if len(data) % 2:
        data += b"\0"
    value = sum(struct.unpack(f"!{len(data) // 2}H", data))
    while value >> 16:
        value = (value & 65535) + (value >> 16)
    return value ^ 65535


def udp(marker, side, destination):
    source = socket.inet_aton("198.18.10.11" if side == "a" else "198.18.10.12")
    target = socket.inet_aton(destination)
    payload = struct.pack("!HHHH", 49009, 49009, 8 + len(marker), 0) + marker
    header = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(payload), 0, 0, 64, 17, 0, source, target)
    return header[:10] + struct.pack("!H", checksum(header)) + header[12:] + payload


def main():
    side, case, profile = sys.argv[1:]
    if side not in {"a", "b"} or profile not in {"data", "bypass"} or not case.isalnum():
        raise SystemExit("invalid probe input")
    source, peer, switch = (PEER_A, PEER_B, SWITCH_A) if side == "a" else (PEER_B, PEER_A, SWITCH_B)
    src_ip, dst_ip = ("198.18.10.11", "198.18.10.12") if side == "a" else ("198.18.10.12", "198.18.10.11")
    with socket.socket(socket.AF_PACKET, socket.SOCK_RAW) as channel:
        channel.bind(("access0", 0))

        def send(dst, ether_type, label, payload):
            marker = f"RLAB09-{case}-{side}-{label}!".encode()
            frame = dst + source + struct.pack("!H", ether_type) + payload(marker)
            channel.send(frame.ljust(60, b"\0"))

        if profile == "data":
            send(peer, 0x0800, "udp", lambda marker: udp(marker, side, dst_ip))
        else:
            send(switch, 0x0800, "router", lambda marker: udp(marker, side, "198.18.20.2"))
            send(RADIUS, 0x0800, "direct", lambda marker: udp(marker, side, "198.18.20.2"))
            send(b"\xff" * 6, 0x0800, "bcast", lambda marker: udp(marker, side, "198.18.10.255"))
            send(bytes.fromhex("01005e000001"), 0x0800, "mcast",
                 lambda marker: udp(marker, side, "224.0.0.1"))
            send(bytes.fromhex("025200000999"), 0x0800, "unknown", lambda marker: udp(marker, side, dst_ip))
            send(peer, 0x8100, "vlan", lambda marker: b"\x00\x09\x08\x00" + udp(marker, side, dst_ip))
            # IPv6 Neighbor Solicitation with a test padding option.
            target = socket.inet_pton(socket.AF_INET6, "fe80::90")
            src6 = socket.inet_pton(socket.AF_INET6, "fe80::11" if side == "a" else "fe80::12")
            dst6 = socket.inet_pton(socket.AF_INET6, "ff02::1:ff00:90")

            def neighbor(marker):
                option_units = (2 + len(marker) + 7) // 8
                option = (bytes([0xfd, option_units]) + marker).ljust(option_units * 8, b"\0")
                message = b"\x87\x00\x00\x00" + b"\0" * 4 + target + option
                csum = checksum(src6 + dst6 + struct.pack("!I3xB", len(message), 58) + message)
                return (struct.pack("!IHBB", 0x60000000, len(message), 58, 255) + src6 + dst6
                        + message[:2] + struct.pack("!H", csum) + message[4:])

            send(bytes.fromhex("3333ff000090"), 0x86dd, "nd", neighbor)
            send(b"\xff" * 6, 0x0806, "arp",
                 lambda marker: struct.pack("!HHBBH", 1, 0x0800, 6, 4, 1)
                 + source + socket.inet_aton(src_ip) + b"\0" * 6
                 + socket.inet_aton("198.18.10.99") + marker)


if __name__ == "__main__":
    main()
