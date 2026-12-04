#!/usr/bin/env python3
"""Verify the integrated decision in the dedicated STEP 07-C lab overlay."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shlex
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts/step09"))
from run_switch_trial import Trial, ROLES, MEDIA, HOME, STAGE, payload, run_path, exclusive_json


class AdmissionTrial(Trial):
    switch_binary = HOME + "/step10-adm-final/switch_controller"
    switch_args = ""

    def __init__(self, run, label, record, mode):
        super().__init__(run, label, record)
        self.base = f"{HOME}/step10-{label}"
        self.mode = mode

    def initialize(self):
        for role in ROLES:
            self.cmd(role, f"umask 077; mkdir -m 700 {self.base}")
        self.start_radius()
        self.cmd("radius", "for i in {1..40}; do ss -Hlun | grep -q '198.18.20.2:1812' "
                 "&& break; sleep .1; done; ss -Hlun | grep '198.18.20.2:1812'")
        nas = self.base + "/nas"
        self.start_nas(nas)
        self.wait_path("switch", nas + "/control/lan-a")
        self.wait_path("switch", nas + "/control/lan-b")
        base = self.base
        self.cmd("switch",
                 f"tables=$(sudo env LD_LIBRARY_PATH={STAGE}/usr/lib/x86_64-linux-gnu "
                 f"{STAGE}/usr/sbin/nft list tables) && "
                 f"! printf '%s\\n' \"$tables\" | grep -Fx 'table bridge rlab10' && "
                 f"sudo test ! -e /sys/class/net/br-rlab10 && "
                 f"sudo ip link add br-rlab10 type bridge && sudo ip link set br-rlab10 up")
        self.bridge = True
        cfg = (f"bridge=br-rlab10\nport_a=lan-a\nport_b=lan-b\n"
               f"mac_a=02:52:00:00:01:01\nmac_b=02:52:00:00:02:01\n"
               f"control_a={nas}/control/lan-a\ncontrol_b={nas}/control/lan-b\n"
               "radius_session_seconds=300\n")
        self.cmd("switch", f"printf %s {shlex.quote(cfg)} > {base}/switch.conf && "
                 f"mkfifo {base}/menu && chmod 600 {base}/menu")
        self.launch("switch", "switch", "bash -c " + shlex.quote(
            f"exec 0<>{base}/menu; export RLAB_TRIAL_ID={self.label}; "
            f"exec env LD_LIBRARY_PATH={STAGE}/usr/lib/x86_64-linux-gnu "
            f"stdbuf -oL {self.switch_binary} {base}/switch.conf {self.switch_args}"))
        self.status(False)
        # Initial closed table was read back before the ports enter the bridge.
        self.cmd("switch", "sudo ip link set lan-a master br-rlab10 && sudo ip link set lan-b master br-rlab10")
        for side in ("a", "b"):
            self.start_peer(side)
        time.sleep(1.2)

    def start_radius(self):
        self.launch("radius", "radius", f"bash {MEDIA}/start_admission_radius.sh {self.base}/radius {self.mode}")

    def start_nas(self, nas):
        self.launch("switch", "nas", f"bash {MEDIA}/freeradius3_wired.sh switch {MEDIA} {nas} "
                    f"{HOME}/step10-adm-nas-final/hostapd-2.12.1/hostapd/hostapd")

    def status(self, open_state, decision=None):
        path = self.base
        expected = "applied" if open_state else "closed"
        for _ in range(12):
            self.cmd("switch", "timeout 1 sh -c " + shlex.quote(f"echo status > {path}/menu"))
            result = self.cmd("switch", f"grep '^accepted_a=' {path}/switch.console | tail -1")
            line = next((value for value in payload(result) if value.startswith("accepted_a=")), "")
            if f"transfer={expected} " in line and (decision is None or decision in line):
                return line
            time.sleep(0.15)
        raise RuntimeError("Expected controller readback was not observed")

    def exchange(self, name, allow, status=None):
        result = self.record.setdefault("cases", {}).setdefault(name, {})
        result["status"] = self.status(allow) if status is None else status
        result["before"] = self.nft("-j list table bridge rlab10")
        with ThreadPoolExecutor(max_workers=2) as pool:
            def probe(side):
                peer = "12" if side == "a" else "11"
                marker = self.cmd(side, f"sudo python3 {MEDIA}/send_probes.py {side} {self.label}{name} data")
                ping = self.cmd(side, f"sudo ping -n -I access0 -c 1 -W 1 198.18.10.{peer}",
                                expected=0 if allow else 1)
                return {"marker": marker, "ping": ping}
            result["endpoints"] = dict(zip(("a", "b"), pool.map(probe, ("a", "b"))))
        result["after"] = self.nft("-j list table bridge rlab10")

    def exercise(self):
        self.exchange("initial", False)
        self.authenticate("a")
        self.record["only_a"] = self.status(False, "admission_a=allow admission_b=unknown")
        self.authenticate("b")
        allowed = self.mode != "deny-b"
        self.record["both"] = self.status(allowed, "admission_a=allow admission_b=" + ("allow" if allowed else "deny"))
        assert re.search(r"accepted_a=1 accepted_b=1", self.record["both"])
        self.exchange("admission", allowed)
        if self.mode == "expire":
            # The test RADIUS session expires on its own; never send LOGOFF here.
            time.sleep(31)
            self.exchange("expired", False)
        else:
            self.control("a", "logoff")
            self.exchange("logoff", False)

    def cleanup(self):
        if self.bridge:
            self.cmd("switch", "timeout 1 sh -c " + shlex.quote(f"echo quit > {self.base}/menu"),
                     expected=None)
            self.cmd("switch", "sudo ip link set lan-a nomaster && sudo ip link set lan-b nomaster",
                     expected=None)
            self.cmd("switch", f"sudo env LD_LIBRARY_PATH={STAGE}/usr/lib/x86_64-linux-gnu "
                     f"{STAGE}/usr/sbin/nft flush set bridge rlab10 permission", expected=None)
            self.cmd("switch", "sudo ip link delete br-rlab10")
            self.cmd("switch", f"sudo env LD_LIBRARY_PATH={STAGE}/usr/lib/x86_64-linux-gnu "
                     f"{STAGE}/usr/sbin/nft delete table bridge rlab10", expected=None)
            self.bridge = False
        super().cleanup()


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("label")
    parser.add_argument("mode", choices=("allow", "deny-b", "expire"))
    args = parser.parse_args()
    if not re.fullmatch(r"[a-zA-Z0-9]{1,15}", args.label):
        parser.error("use a short alphanumeric trial label")
    out = args.run / f"step10-{args.label}.json"
    if out.exists():
        parser.error("choose a new label")
    record = {}
    try:
        AdmissionTrial(args.run, args.label, record, args.mode).run_trial()
    finally:
        exclusive_json(out, record)


if __name__ == "__main__":
    main()
