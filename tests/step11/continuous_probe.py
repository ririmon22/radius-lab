"""Generate and count independent, sequenced UDP probes on an access NIC."""
import json
import socket
import sys
import time

side, label, seconds = sys.argv[1:]
local, peer = ("11", "12") if side == "a" else ("12", "11")
peer = ("198.18.10." + peer, 40000)
marker = f"S11/{label}/{side}/".encode()
expected = f"S11/{label}/{'b' if side == 'a' else 'a'}/".encode()
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, b"access0\0")
    sock.bind(("198.18.10." + local, 40000))
    sock.setblocking(False)
    sent = received = 0
    first = last = None
    start = time.monotonic()
    end = start + int(seconds)
    next_send = start
    while True:
        now = time.monotonic()
        if now >= end:
            break
        if now >= next_send:
            sock.sendto(marker + str(sent).encode() + b"!", peer)
            sent += 1
            next_send = now + 0.010
        for _ in range(32):
            try:
                packet, sender = sock.recvfrom(128)
            except BlockingIOError:
                break
            if sender == peer and packet.startswith(expected) and packet.endswith(b"!"):
                seq = packet[len(expected):-1]
                if seq.isdigit():
                    first = int(seq) if first is None else first
                    last = int(seq)
                    received += 1
        time.sleep(0.001)
print(json.dumps(dict(sent=sent, received=received, first_seq=first, last_seq=last)))
