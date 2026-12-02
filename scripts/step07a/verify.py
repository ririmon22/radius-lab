#!/usr/bin/env python3
"""Measure the running, isolated STEP 07-A lab through QMP and guest serial."""
import argparse
from contextlib import ExitStack
import json
import os
from pathlib import Path
import re
import secrets
import socket
import subprocess
import time

from lab import NODES, exclusive_json, qmp, recorded_pid, run_path


class Console:
    def __init__(self, endpoint):
        self.peer = socket.socket(socket.AF_UNIX)
        self.peer.settimeout(90)
        self.peer.connect(str(endpoint))
        self.buffer = b""

    def close(self):
        self.peer.close()

    def receive(self, expression):
        pattern = re.compile(expression, re.M | re.I)
        while True:
            match = pattern.search(self.buffer)
            if match:
                output = self.buffer[:match.start()]
                self.buffer = self.buffer[match.end():]
                return output.decode(errors="replace").replace("\r", ""), match
            chunk = self.peer.recv(4096)
            if not chunk:
                raise EOFError("serial disconnected")
            self.buffer += chunk
            if len(self.buffer) > 1024 * 1024:
                raise ValueError("serial output exceeds limit")

    def send(self, text):
        self.peer.sendall(text.encode() + b"\r")

    def login(self, password_file):
        self.peer.settimeout(5)
        deadline = time.monotonic() + 300
        try:
            while True:
                self.peer.sendall(b"\x03\r\n")
                try:
                    _, prompt = self.receive(rb"(?:^|[\r\n])(?:[^\r\n]*login: ?|[^\r\n]*\$ +)")
                    break
                except TimeoutError:
                    if time.monotonic() >= deadline:
                        raise TimeoutError("no login or shell prompt on guest serial")
        finally:
            self.peer.settimeout(90)
        if b"login:" in prompt[0]:
            self.send("lab")
            self.receive(rb"password: ?")
            self.send(password_file.read_text().strip())
            self.receive(rb"(?:^|[\r\n])[^\r\n]*\$ +")
        self.send("stty -echo")
        self.command("true")

    def command(self, instruction, expected=None):
        token = secrets.token_hex(6)
        start = time.time_ns()
        self.send(f"printf '\\n'; {{ {instruction}; }}; rc=$?; printf '\\nLAB-{token}:%s\\n' \"$rc\"")
        output, match = self.receive(f"^LAB-{token}:([0-9]+)\\r*$".encode())
        end = time.time_ns()
        code = int(match[1])
        if expected is not None and code != expected:
            raise RuntimeError(f"guest command returned {code}: {instruction}: {output[-1200:]}")
        return {"command": instruction, "status": code, "output": output.strip(),
                "host_start_ns": start, "host_end_ns": end}


def measure_clock(console):
    samples = []
    for _ in range(4):
        sample = console.command("date -u +%s%N", expected=0)
        clock = int(sample["output"].splitlines()[-1])
        samples.append({"min_ms": (clock - sample["host_end_ns"]) / 1e6,
                        "max_ms": (clock - sample["host_start_ns"]) / 1e6,
                        "roundtrip_ms": (sample["host_end_ns"] - sample["host_start_ns"]) / 1e6})
    return min(samples, key=lambda sample: sample["roundtrip_ms"])


def resources(run):
    pids = [str(recorded_pid(run / name)) for name in NODES]
    info = subprocess.check_output(["ps", "-p", ",".join(pids), "-o", "pid=,rss=,pcpu=,nlwp="],
                                   text=True)
    by_pid = {parts[0]: {"rss_KiB": int(parts[1]), "lifetime_cpu_pct": float(parts[2]),
                         "threads": int(parts[3])} for line in info.splitlines()
              if (parts := line.split())}
    memory = Path("/proc/meminfo").read_text()
    selected = {key: int(re.search(fr"^{key}:\s+(\d+)", memory, re.M).group(1))
                for key in ("MemTotal", "MemAvailable", "SwapTotal", "SwapFree")}
    return {"qemu": dict(zip(NODES, (by_pid[pid] for pid in pids))), "host_memory_KiB": selected,
            "overlay_allocated_bytes": {name: (run / name / "disk.qcow2").stat().st_blocks * 512
                                        for name in NODES},
            "load_average": list(os.getloadavg())}


def ping(console, address, interface, expected):
    result = console.command(f"sudo -n ping -n -I {interface} -c 2 -W 1 {address}", expected=expected)
    if expected == 0 and "2 received" not in result["output"]:
        raise RuntimeError(f"partial delivery on {interface}: {result['output']}")
    return result


def carrier(console, interface):
    return int(console.command(f"cat /sys/class/net/{interface}/carrier", expected=0)["output"]
               .splitlines()[-1])


def check_link(switch, endpoint, interface, address):
    switch.command(f"sudo ip -4 addr add 198.18.10.1/24 dev {interface}", expected=0)
    try:
        return {"peer_to_switch": ping(endpoint, "198.18.10.1", "access0", 0),
                "switch_to_peer": ping(switch, address, interface, 0)}
    finally:
        switch.command(f"sudo ip -4 addr del 198.18.10.1/24 dev {interface}", expected=0)


def link_toggle(switch, endpoint, runtime):
    qmp_path = runtime / "switch.qmp"
    switch.command("sudo ip -4 addr add 198.18.10.1/24 dev lan-a", expected=0)
    try:
        values = [{"switch": carrier(switch, "lan-a"), "a": carrier(endpoint, "access0")}]
        try:
            qmp(qmp_path, "set_link", {"name": "as-nic", "up": False})
            values.append({"switch": carrier(switch, "lan-a"), "a": carrier(endpoint, "access0")})
            blocked = ping(endpoint, "198.18.10.1", "access0", 1)
        finally:
            qmp(qmp_path, "set_link", {"name": "as-nic", "up": True})
        restored = ping(endpoint, "198.18.10.1", "access0", 0)
        values.append({"switch": carrier(switch, "lan-a"), "a": carrier(endpoint, "access0")})
        if [row["switch"] for row in values] != [1, 0, 1]:
            raise ValueError(f"unexpected managed carrier sequence: {values}")
        return {"carrier": values, "while_down": blocked, "after_up": restored}
    finally:
        switch.command("sudo ip -4 addr del 198.18.10.1/24 dev lan-a", expected=0)


def isolation(console, peer_ip, peer_mac):
    result = {"arp": ping(console, peer_ip, "access0", 1)}
    console.command(f"sudo ip neigh replace {peer_ip} lladdr {peer_mac} nud permanent dev access0",
                    expected=0)
    try:
        result["unicast"] = ping(console, peer_ip, "access0", 1)
    finally:
        console.command(f"sudo ip neigh del {peer_ip} dev access0", expected=0)
    return result


def verify(run, filename):
    runtime = Path(json.loads((run / "runtime.json").read_text()))
    if filename.exists():
        raise FileExistsError(filename)
    with ExitStack() as stack:
        consoles = {}
        captures = {"qmp": {}, "guests": {}, "time_offsets": {}}
        for name, spec in NODES.items():
            peer = Console(runtime / f"{name}.serial")
            stack.callback(peer.close)
            consoles[name] = peer
            try:
                peer.login(run / name / "console-password")
            except TimeoutError as error:
                raise TimeoutError(f"{name}: serial login timed out") from error
            console = peer.command(
                'hostname; . /etc/os-release; echo "$PRETTY_NAME"; uname -r; '
                'ip -br link; ip -br addr; ip -4 route show; ip -6 route show; '
                'ip -4 route show default; ip -6 route show default; '
                'sysctl net.ipv4.ip_forward net.ipv6.conf.all.forwarding; '
                'cloud-init status --wait', expected=0)
            if (re.search(r"^default\b", console["output"], re.M) or "ip_forward = 0" not in console["output"]
                    or "forwarding = 0" not in console["output"]):
                raise ValueError(f"unexpected guest routing setup: {name}")
            link_names = peer.command("ls -1 /sys/class/net", expected=0)["output"].splitlines()
            expected_links = {"lo", *(link["name"] for link in spec["links"])}
            if set(line for line in link_names if re.fullmatch(r"[a-z0-9-]+", line)) != expected_links:
                raise ValueError(f"unexpected interfaces for {name}")
            for link in spec["links"]:
                peer.command(f"test ! -e /sys/class/net/{link['name']}/master", expected=0)
            captures["guests"][name] = console
            identity = peer.command("cloud-init query instance_id", expected=0)
            captures.setdefault("identities", {})[name] = identity["output"].splitlines()[-1]
            captures["qmp"][name] = {
                "kvm": qmp(runtime / f"{name}.qmp", "query-kvm"),
                "status": qmp(runtime / f"{name}.qmp", "query-status")}
            print(f"{name}: serial login and guest setup confirmed", flush=True)
        captures["resources"] = resources(run)
        for name, peer in consoles.items():
            captures["time_offsets"][name] = measure_clock(peer)
        switch = consoles["switch"]
        captures["links"] = {
            "as": check_link(switch, consoles["a"], "lan-a", "198.18.10.11"),
            "bs": check_link(switch, consoles["b"], "lan-b", "198.18.10.12"),
            "sr": {"peer_to_switch": ping(consoles["radius"], "198.18.20.1", "radius0", 0),
                   "switch_to_peer": ping(switch, "198.18.20.2", "radius0", 0)},
        }
        captures["isolation"] = {
            "a_to_b": isolation(consoles["a"], "198.18.10.12", "02:52:00:00:02:01"),
            "b_to_a": isolation(consoles["b"], "198.18.10.11", "02:52:00:00:01:01")}
        captures["managed_link_toggle"] = link_toggle(switch, consoles["a"], runtime)
        for peer in consoles.values():
            peer.send("exit")
    exclusive_json(filename, captures)
    print("verified serial, KVM, delivery, isolation, carrier and clocks", flush=True)


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("output", type=run_path)
    args = parser.parse_args()
    verify(args.run, args.output)


if __name__ == "__main__":
    main()
