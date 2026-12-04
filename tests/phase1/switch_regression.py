#!/usr/bin/env python3
"""Run the Phase 0 baseline against the rebuilt Switch Controller."""
import argparse
import os
from pathlib import Path
import re
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step11"))
from integration_trial import IntegrationTrial, exclusive_json, run_path


class SwitchRegression(IntegrationTrial):
    switch_binary = "/home/lab/phase1-switch-reg-01/switch_controller"

    def exercise(self):
        time.sleep(15)
        self.exchange("initial", False)
        for side in ("a", "b"):
            self.record[f"authenticated_{side}"] = self.authenticate_product(side)
        self.exchange("baseline", True)
        self.record["unrelated_change"] = self.cmd(
            "switch", "sudo ip link add rlreg-u type veth peer name rlreg-v && "
            "(sudo ip link set rlreg-u up; rc=$?; sudo ip link delete rlreg-u && exit \"$rc\")")
        self.exchange("unrelated", True)
        self.disconnect(False)
        self.record["carrier_down"] = self.cmd("switch", "cat /sys/class/net/lan-a/carrier")
        self.exchange("down", False)
        self.disconnect(True)
        self.record["carrier_up"] = self.cmd("switch", "cat /sys/class/net/lan-a/carrier")
        self.exchange("restored", False)


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("label")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-zA-Z0-9]{1,15}", args.label):
        parser.error("use a short alphanumeric label")
    out = args.run / f"phase1-{args.label}.json"
    if out.exists():
        parser.error("choose a new label")
    record = {}
    try:
        SwitchRegression(args.run, args.label, record, "allow").run_trial()
    finally:
        exclusive_json(out, record)


if __name__ == "__main__":
    main()
