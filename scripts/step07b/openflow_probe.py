#!/usr/bin/env python3
"""Check OpenFlow 1.3 Hello, Features and Barrier on a local fixture socket."""
import socket
import struct
import sys

HEADER = struct.Struct("!BBHI")
VERSION = 4


def read_exact(peer, size):
    result = bytearray()
    while len(result) < size:
        chunk = peer.recv(size - len(result))
        if not chunk:
            raise EOFError("OpenFlow peer disconnected")
        result.extend(chunk)
    return result


def exchange(peer, request, expected, transaction):
    peer.sendall(HEADER.pack(VERSION, request, HEADER.size, transaction))
    version, kind, length, received_id = HEADER.unpack(read_exact(peer, HEADER.size))
    if version != VERSION or kind != expected or length < HEADER.size:
        raise ValueError(f"unexpected OpenFlow header: version={version}, kind={kind}, length={length}")
    if request != 0 and received_id != transaction:
        raise ValueError("OpenFlow transaction ID mismatch")
    return read_exact(peer, length - HEADER.size)


with socket.socket(socket.AF_UNIX) as peer:
    peer.settimeout(5)
    peer.connect(sys.argv[1])
    exchange(peer, 0, 0, 1)
    features = exchange(peer, 5, 6, 2)
    exchange(peer, 20, 21, 3)
    if len(features) != 24:
        raise ValueError("unexpected OpenFlow 1.3 features body")
    print("OpenFlow 1.3 Hello, Features Reply and Barrier Reply confirmed")
