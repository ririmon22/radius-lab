#!/usr/bin/env python3
"""Exercise delivered CAK in the isolated four-QEMU-guest topology."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import re
import shlex
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "phase3"))
from wired_teap_trial import WiredTeapTrial, exclusive_json, run_path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "phase1"))
from summarize_protected import packets, summarize


class PairedTrial(WiredTeapTrial):
    phase4 = True
    phase5 = True
    trace_radius = True
    switch_args = "--protected"
    pair_id = hashlib.sha256(b"phase4-device-a").hexdigest()[:32]
    kay_tree = "/home/lab/phase5-kay-peer-01/wpa_supplicant-2.12"
    protected_table = False

    def start_peer(self, side):
        path = self.base + "/kay"
        config = "ap_scan=0\nnetwork={\n key_mgmt=NONE\n macsec_policy=1\n macsec_replay_protect=1\n}\n"
        self.cmd(side, f"umask 077; mkdir -m 700 {path} && "
                 f"printf %s {shlex.quote(config)} > {path}/mka.conf && "
                 f"printf '0\\n' | sudo tee {path}/generations >/dev/null && sudo chmod 600 {path}/generations && sudo chown root:root {path}")
        self.launch(side, "kay", f"env RLAB_TEAP_CAK_LISTEN={path}/cak.sock "
                    f"RLAB_TEAP_KAY_JOURNAL={path}/generations RLAB_TEAP_PHASE5_PAIR={self.pair_id} "
                    f"{self.kay_tree}/wpa_supplicant/wpa_supplicant -D macsec_linux -i access0 -c {path}/mka.conf")
        self.wait_path(side, f"{path}/cak.sock")
        super().start_peer(side)

    def initialize(self):
        super().initialize()
        self.nft("add table bridge rlab5trial")
        self.protected_table = True
        self.nft("add chain bridge rlab5trial guard '{ type filter hook forward priority -20; policy accept; }'")
        self.nft("add set bridge rlab5trial permit '{ type ether_type; flags timeout; }'")
        self.nft("add rule bridge rlab5trial guard ether type @permit accept")
        self.nft("add rule bridge rlab5trial guard ether type 0x88e5 counter drop")

    def cleanup(self):
        if self.protected_table:
            self.nft("delete table bridge rlab5trial")
        super().cleanup()

    def exercise(self):
        self.exchange("initial", False)
        for side in ("a", "b"):
            self.control(side, "enable_network 0")
        if self.mode == "unreceived":
            for side in ("a", "b"):
                log = f"{self.base}/peer1.console"
                self.record[f"rejected_{side}"] = self.cmd(
                    side, f"for i in {{1..50}}; do grep -q CTRL-EVENT-EAP-FAILURE {log} && break; "
                    f"sleep .2; done; grep -F CTRL-EVENT-EAP-FAILURE {log} && "
                    f"! grep -q CTRL-EVENT-EAP-SUCCESS {log}")
                self.cmd(side, "! ip -o link show type macsec | grep -q .")
            self.exchange("unreceived", False)
            time.sleep(16)
            for side in ("a", "b"):
                self.record[f"closed_{side}"] = self.cmd(
                    side, f"! grep -q 'Delivered MKA participant active' {self.base}/kay.console && "
                    "! sudo ip macsec show | grep -Eq '^[[:space:]]+[0-3]: PN .*state on'")
            self.exchange("afterexpiry", False)
            return

        def final_eap(side):
            log = self.base + "/peer1.console"
            return self.cmd(side, f"for i in {{1..75}}; do grep -q 'CTRL-EVENT-EAP-SUCCESS' {log} && break; "
                            f"sleep .15; done; grep --color=never -F 'CTRL-EVENT-EAP-SUCCESS' {log}")

        with ThreadPoolExecutor(max_workers=2) as pool:
            self.record["final_eap"] = dict(zip(("a", "b"), pool.map(final_eap, ("a", "b"))))
        self.record["gate"] = self.status(True, "admission_a=allow admission_b=allow")
        self.record["evidence"] = self.cmd(
            "radius", f"test $(grep -c 'Phase 4: Evidence accepted' {self.base}/radius.console) -eq 2")
        self.exchange("plain", False, self.record["gate"])
        interfaces = {}
        for index, side in enumerate(("a", "b"), 11):
            kay_log = self.base + "/kay.console"
            self.record[f"lease_{side}"] = self.cmd(
                side, f"grep -E '^RLAB: Delivered MKA participant active generation=1$' {kay_log}")
            counts = r"""awk '/TXSC:/ {d="tx"} /RXSC:/ {d="rx"} /^[[:space:]]+[0-3]: PN .*state on/ {if (d) {n[d]++}}
                   END {if (!n["tx"] || !n["rx"]) exit 1; print "TX=" n["tx"] " RX=" n["rx"]}'"""
            self.record[f"sa_{side}"] = self.cmd(
                side, f"(for i in {{1..30}}; do sudo ip macsec show | {counts} && exit 0; sleep .15; done; exit 1)")
            found = self.cmd(side, "ip -o link show type macsec")
            line = next(line for line in found["output"].splitlines() if "@access0:" in line)
            interface = line.split()[1].split("@")[0]
            if not re.fullmatch(r"[a-zA-Z0-9_-]+", interface):
                raise ValueError("Invalid SecY interface")
            interfaces[side] = interface
            self.cmd(side, f"sudo ip addr add 198.18.31.{index}/24 dev {interface}")
        self.nft("add element bridge rlab5trial permit '{ 0x88e5 timeout 2s }'")

        def packet(side):
            suffix = 12 if side == "a" else 11
            return self.cmd(side, f"sudo ping -n -I {interfaces[side]} -c 1 -W 1 198.18.31.{suffix}")

        with ThreadPoolExecutor(max_workers=2) as pool:
            self.record["macsec_ping"] = dict(zip(("a", "b"), pool.map(packet, ("a", "b"))))
        for sender, receiver, src, dst in (("a", "b", 11, 12), ("b", "a", 12, 11)):
            prefix = "import socket; s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.settimeout(2); "
            marker = f"paired-cak-{self.label}-{sender}".encode()
            rx = (prefix + f"s.setsockopt(socket.SOL_SOCKET,socket.SO_BINDTODEVICE,{(interfaces[receiver] + chr(0)).encode()!r}); "
                  f"s.bind(('198.18.31.{dst}',40101)); print('ready'); "
                  f"d,a=s.recvfrom(200); assert d=={marker!r} and a[0]=='198.18.31.{src}'; s.sendto(d,a); "
                  "print('application received')")
            tx = (prefix + f"s.setsockopt(socket.SOL_SOCKET,socket.SO_BINDTODEVICE,{(interfaces[sender] + chr(0)).encode()!r}); "
                  f"s.bind(('198.18.31.{src}',0)); s.sendto({marker!r},('198.18.31.{dst}',40101)); "
                  f"d,a=s.recvfrom(200); assert d=={marker!r} and a[0]=='198.18.31.{dst}'; "
                  "print('application reply received')")
            job = f"udp-{sender}"
            self.launch(receiver, job, "python3 -u -c " + shlex.quote(rx))
            self.cmd(receiver, f"for i in {{1..12}}; do grep -Fxq ready {self.base}/{job}.console && break; sleep .1; done; "
                     f"grep -Fx ready {self.base}/{job}.console")
            self.status(True, "admission_a=allow admission_b=allow")
            self.nft("flush set bridge rlab5trial permit")
            self.nft("add element bridge rlab5trial permit '{ 0x88e5 timeout 2s }'")
            self.record[f"udp_{sender}"] = self.cmd(sender, "sudo python3 -c " + shlex.quote(tx))
            self.record[f"udp_rx_{receiver}"] = self.cmd(receiver, f"grep -Fx 'application received' {self.base}/{job}.console")
        self.record["staged_rules"] = self.nft("-j list table bridge rlab5trial")
        self.nft("flush set bridge rlab5trial permit")
        for side in ("a", "b"):
            log = f"{self.base}/kay.console"
            self.record[f"expired_{side}"] = self.cmd(
                side, f"for i in {{1..90}}; do grep -q 'Delivered MKA participant removed' {log} && break; "
                f"sleep .2; done; grep -F 'Delivered MKA participant removed' {log} && "
                "! sudo ip macsec show | grep -Eq '^[[:space:]]+[0-3]: PN .*state on'")


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("label")
    parser.add_argument("--unreceived", action="store_true")
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9]{1,15}", args.label):
        parser.error("choose a short alphanumeric label")
    out = args.run / f"phase5-macsec-{args.label}.json"
    if out.exists():
        parser.error("choose a new label")
    record = {}
    captures = {link: args.run / "switch" / f"{link}.pcap" for link in ("as", "bs", "sr")}
    start = {link: max((timestamp for timestamp, _ in packets(path)), default=0) + 1
             for link, path in captures.items()}
    try:
        PairedTrial(args.run, args.label, record, "unreceived" if args.unreceived else "allow").run_trial()
        evidence = {}
        for link, path in captures.items():
            end = max((timestamp for timestamp, _ in packets(path)), default=0)
            evidence[link] = {
                "from_capture_us": start[link], "until_capture_us": end,
                "protocols": {" ".join(role_and_kind): total
                              for role_and_kind, total in summarize(path, start[link], end).items()},
            }
        record["capture"] = evidence
        assert not any("mka" in tag or "macsec" in tag for tag in evidence["sr"]["protocols"])
        for link in ("as", "bs"):
            total = sum(count for tag, count in evidence[link]["protocols"].items()
                        if "macsec_encrypted" in tag)
            assert total == 0 if args.unreceived else total > 0
    finally:
        exclusive_json(out, record)


if __name__ == "__main__":
    main()
