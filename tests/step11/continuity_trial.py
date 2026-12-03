#!/usr/bin/env python3
"""Measure established-session expiry, carrier cycling, or controller loss."""
import argparse
import base64
import os
from pathlib import Path
import re
import shlex
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step10"))
from product_trial import ProductTrial, HOME, MEDIA, exclusive_json, run_path
from admission_trial import AdmissionTrial


class ContinuityTrial(ProductTrial):
    def start_peer(self, side):
        if self.mode == "nasexpiry":
            AdmissionTrial.start_peer(self, side)
        else:
            super().start_peer(side)

    def start_nas(self, path):
        fixture = self.base + "/nas-launch.sh"
        self.cmd("switch", f"sed 's/timeout -k 5 150 /timeout -k 5 430 /' "
                 f"{MEDIA}/freeradius3_wired.sh > {fixture} && grep -q 'timeout -k 5 430 ' {fixture}")
        self.launch("switch", "nas", f"bash {fixture} switch {MEDIA} {path} "
                    f"{HOME}/step10-adm-nas-final/hostapd-2.12.1/hostapd/hostapd")

    def start_streams(self, seconds):
        encoded = base64.b64encode(Path(__file__).with_name("continuous_probe.py").read_bytes()).decode()
        for side in ("a", "b"):
            path = self.base + "/continuous.py"
            self.cmd(side, f"printf %s {encoded} | base64 -d > {path}")
            self.launch(side, "continuous", f"python3 {path} {side} {self.label} {seconds}")

    def capture_counters(self):
        return self.nft("-j list table bridge rlab10")

    def mark_fault(self, index):
        code = ("import socket; s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); "
                f"s.sendto(b'S11/{self.label}/f/{index}!', ('198.18.10.11',40000))")
        self.cmd("b", f"python3 -c {shlex.quote(code)}")

    def exercise(self):
        # Keep bridge attachment notifications outside the measurement window.
        time.sleep(15)
        begun = time.monotonic()
        for side in ("a", "b"):
            if self.mode == "nasexpiry":
                self.authenticate(side)
            else:
                self.menu_send(side, "start")
                self.record[f"auth_{side}"] = self.observe(side, "status", "authentication=", "success")
        self.record["initial_open"] = self.status(True)
        expiry = self.mode in ("expiry", "nasexpiry")
        if expiry:
            self.start_streams(323)
            time.sleep(max(0, begun + 30 - time.monotonic()))
            self.record["before_fault"] = self.capture_counters()
            self.mark_fault(0)
            self.menu_send("radius", "stop")
            self.record["radius_offline"] = self.observe("radius", "status", "server=", "offline")
            self.record["fault"] = self.cmd("radius", "! ss -Hlun | grep -Fq '198.18.20.2:1812'")
            self.mark_fault(1)
            try:
                self.record["still_open"] = self.status(True)
            except RuntimeError:
                self.record["still_open"] = "open state unverified"
            time.sleep(max(0, begun + 315 - time.monotonic()))
            self.record["after_expiry"] = self.status(False)
        else:
            self.start_streams(16)
            time.sleep(2)
            self.record["before_fault"] = self.capture_counters()
            self.mark_fault(0)
            if self.mode == "link":
                self.disconnect(False)
                self.mark_fault(1)
                self.record["fault"] = self.cmd("switch", "cat /sys/class/net/lan-a/carrier")
                self.record["closed"] = self.status(False)
                self.disconnect(True)
                self.record["restored"] = self.cmd("switch", "cat /sys/class/net/lan-a/carrier")
                self.mark_fault(2)
                self.record["closed_after_restore"] = self.status(False)
            else:
                pid = self.base + "/switch.pid"
                self.record["fault"] = self.cmd("switch", f'p=$(sudo cat {pid}) && '
                    f'ps -p "$p" -o args= | grep -Fq {self.base}/switch.conf && sudo kill -KILL "$p"')
                self.mark_fault(1)
                time.sleep(4)
        time.sleep(16)
        self.record["after_fault"] = self.capture_counters()
        for side in ("a", "b"):
            self.record[f"stream_{side}"] = self.cmd(
                side, f"grep --color=never '^{{' {self.base}/continuous.console")
        if expiry:
            self.record["nas_timeout"] = self.cmd(
                "switch", f"sudo grep -F 'session timeout' {self.base}/nas/hostapd.log", expected=None)


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("label")
    parser.add_argument("mode", choices=("expiry", "nasexpiry", "link", "controller"))
    args = parser.parse_args()
    if not re.fullmatch(r"s11[a-zA-Z0-9]{1,12}", args.label):
        parser.error("use a unique short label beginning with s11")
    out = args.run / f"step11-{args.label}.json"
    if out.exists():
        parser.error("choose a new label")
    record = {"mode": args.mode}
    try:
        ContinuityTrial(args.run, args.label, record, args.mode).run_trial()
    finally:
        exclusive_json(out, record)


if __name__ == "__main__":
    main()
