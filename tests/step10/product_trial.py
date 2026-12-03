#!/usr/bin/env python3
"""Exercise the three product roles on the existing isolated 4VM overlay."""
import argparse
import json
import os
import re
import shlex
import time

from admission_trial import AdmissionTrial, HOME, MEDIA, exclusive_json, run_path
from run_switch_trial import SOURCE, payload


class ProductTrial(AdmissionTrial):
    def menu_launch(self, role, command):
        fifo = self.base + "/product.menu"
        self.cmd(role, f"umask 077; mkfifo -m 600 {fifo}")
        self.launch(role, "product", "bash -c " + shlex.quote(
            f"exec 0<>{fifo}; export RLAB_TRIAL_ID={self.label}; exec {command}"))

    def menu_send(self, role, command):
        write = f"printf '%s\\n' {shlex.quote(command)} > {self.base}/product.menu"
        self.cmd(role, "timeout 1 sh -c " + shlex.quote(write))

    def observe(self, role, command, prefix, expected):
        log = self.base + "/product.console"
        snapshot = self.cmd(role, f"wc -l < {log}")
        offset = int(next(line for line in payload(snapshot) if line.strip().isdigit()))
        for _ in range(25):
            self.menu_send(role, command)
            time.sleep(0.2)
            result = self.cmd(role, f"tail -n +{offset + 1} {log} | grep '^{prefix}' | tail -1")
            line = next((line for line in payload(result) if line.startswith(prefix)), "")
            if line and expected in line:
                return line
        raise RuntimeError(f"{role}: expected {expected}")

    def start_radius(self):
        self.menu_launch("radius", f"bash {MEDIA}/start_admission_radius.sh "
                         f"{self.base}/radius allow {HOME}/step10-radius-bin-01/radius_controller")
        self.menu_send("radius", "start")
        self.record["radius_start"] = self.observe("radius", "status", "server=", "ready-observed")

    def start_peer(self, side):
        path = self.base + "/endpoint"
        self.peer_generations[side] = 1
        wpa = SOURCE + "/wpa_supplicant/wpa_supplicant"
        prior = f"{HOME}/step08-live-{side}/peer.conf"
        self.cmd(side, f"sudo install -d -m 700 {path} && "
                 f"sudo sed 's|^ctrl_interface=.*|ctrl_interface={path}/control|' {prior} | "
                 f"sudo tee {path}/peer.conf >/dev/null && sudo chmod 600 {path}/peer.conf")
        self.launch(side, "peer", f"env OPENSSL_CONF={MEDIA}/openssl-policy.cnf "
                    f"{wpa} -D wired -i access0 -c {path}/peer.conf")
        self.wait_path(side, path + "/control/access0")
        local, peer = ("11", "12") if side == "a" else ("12", "11")
        cfg = (f"control={path}/control/access0\ninterface=access0\n"
               f"local=198.18.10.{local}\npeer=198.18.10.{peer}\nport=49100\n")
        self.cmd(side, f"umask 077; printf %s {shlex.quote(cfg)} > {self.base}/supplicant.conf")
        self.menu_launch(side, f"stdbuf -oL {HOME}/step10-supp-bin-01/supplicant "
                         f"{self.base}/supplicant.conf")
        self.observe(side, "status", "authentication=", "idle")

    def exercise(self):
        self.record["idle_send"] = [self.observe(side, "send", "probe=", "blocked") for side in ("a", "b")]
        for side in ("a", "b"):
            self.menu_send(side, "start")
            self.record[f"auth_{side}"] = self.observe(side, "status", "authentication=", "success")
        self.record["gate"] = self.status(True, "admission_a=allow admission_b=allow")
        self.record["before_product_probes"] = self.nft("-j list table bridge rlab10")
        for side in ("a", "b"):
            self.observe(side, "send", "probe=", "sent")
            self.record[f"probe_{side}"] = self.observe(side, "result", "probe=", "received")
        self.record["after_product_probes"] = self.nft("-j list table bridge rlab10")
        self.record["radius_result"] = self.observe("radius", "result", "registration_accepted=",
                                                    "registration_accepted=2 registration_denied=0 eap_completed=2")
        if self.mode == "nas-stop":
            pid = self.base + "/nas.pid"
            self.record["nas_stop"] = self.cmd("switch", f'p=$(sudo cat {pid}) && '
                f'ps -p "$p" -o args= | grep -Fq {self.base}/nas/lan-a.conf && '
                'sudo kill -TERM "$p"')
            self.exchange("nasstop", False, "controller readback collected separately")
            snapshot = self.nft("-j list set bridge rlab10 permission")
            self.record["nas_stop_permissions"] = snapshot
            state = json.loads(next(line for line in payload(snapshot) if line.startswith('{"nftables"')))
            permission = next(item["set"] for item in state["nftables"] if "set" in item)
            if permission.get("elem"):
                raise RuntimeError("Permission set was not empty after the NAS stop")
        else:
            self.menu_send("a", "stop")
            self.observe("a", "status", "authentication=", "idle")
            self.exchange("logoff", False)
        self.menu_send("radius", "stop")
        self.record["radius_stop"] = self.observe("radius", "status", "server=", "offline")
        self.cmd("radius", "! ss -Hlun | grep -Fq '198.18.20.2:1812'")
        for role in ("a", "b", "radius"):
            self.menu_send(role, "quit")
            self.cmd(role, f'(for i in {{1..30}}; do ! sudo kill -0 "$(sudo cat {self.base}/product.pid)" '
                     '2>/dev/null && exit 0; sleep .1; done; exit 1)')

    def cleanup(self):
        super().cleanup()
        self.record["controller_events"] = {}
        for role in ("a", "b", "switch", "radius"):
            name = "switch" if role == "switch" else "product"
            prefix = shlex.quote('{"trial":"' + self.label + '"')
            self.record["controller_events"][role] = self.cmd(
                role, f"grep --color=never -F {prefix} {self.base}/{name}.console", expected=None)


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("label")
    parser.add_argument("--nas-stop", action="store_true")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-zA-Z0-9]{1,15}", args.label):
        parser.error("use a short alphanumeric trial label")
    out = args.run / f"step10-{args.label}.json"
    if out.exists():
        parser.error("choose a new label")
    record = {}
    try:
        ProductTrial(args.run, args.label, record, "nas-stop" if args.nas_stop else "allow").run_trial()
    finally:
        exclusive_json(out, record)


if __name__ == "__main__":
    main()
