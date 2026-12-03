#!/usr/bin/env python3
"""Check B-only admission and RADIUS stop/recovery in the STEP 07-C overlay."""
import argparse
import os
from pathlib import Path
import re
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step10"))
from product_trial import ProductTrial, exclusive_json, run_path


class IntegrationTrial(ProductTrial):
    def listener_absent(self):
        self.cmd("radius", "! ss -Hlun | grep -Fq '198.18.20.2:1812'")

    def authenticate_product(self, side):
        self.menu_send(side, "start")
        return self.observe(side, "status", "authentication=", "success")

    def exercise(self):
        self.record["only_b_auth"] = self.authenticate_product("b")
        self.status(False, "admission_a=unknown admission_b=allow")
        self.exchange("onlyb", False)
        self.menu_send("b", "stop")
        self.observe("b", "status", "authentication=", "idle")
        self.status(False, "accepted_a=0 accepted_b=0")

        self.menu_send("radius", "stop")
        self.record["radius_outage"] = self.observe("radius", "status", "server=", "offline")
        self.listener_absent()
        self.menu_send("a", "start")
        self.record["during_request"] = self.observe("a", "status", "authentication=", "requested")
        self.exchange("outage", False)
        time.sleep(30)
        self.record["during_timeout"] = self.observe("a", "status", "authentication=", "unknown")
        self.record["outage_counters"] = self.observe("radius", "result", "registration_accepted=",
                                                      "registration_accepted=1 registration_denied=0 eap_completed=1")
        self.menu_send("radius", "start")
        self.record["restarted"] = self.observe("radius", "status", "server=", "ready-observed")
        self.cmd("radius", "ss -Hlun | grep -F '198.18.20.2:1812'")
        self.exchange("beforeauth", False)
        for side in ("a", "b"):
            self.record[f"recovered_auth_{side}"] = self.authenticate_product(side)
        self.status(True, "admission_a=allow admission_b=allow")
        self.exchange("recovered", True)
        for side in ("a", "b"):
            self.menu_send(side, "stop")
            self.observe(side, "status", "authentication=", "idle")
        self.status(False, "accepted_a=0 accepted_b=0")
        self.menu_send("radius", "stop")
        self.observe("radius", "status", "server=", "offline")
        self.listener_absent()


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("label")
    args = parser.parse_args()
    if not re.fullmatch(r"s11[a-zA-Z0-9]{1,12}", args.label):
        parser.error("use a unique short label beginning with s11")
    out = args.run / f"step11-{args.label}.json"
    if out.exists():
        parser.error("choose a new label")
    record = {}
    try:
        IntegrationTrial(args.run, args.label, record, "allow").run_trial()
    finally:
        exclusive_json(out, record)


if __name__ == "__main__":
    main()
