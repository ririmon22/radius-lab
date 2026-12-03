#!/usr/bin/env python3
"""Drive a STEP 09 trial on the isolated run-07c-01 overlay and record observations."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
import json
import os
from pathlib import Path
import shlex
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step07a"))
from lab import exclusive_json, qmp, run_path
from verify import Console, measure_clock

ROLES = ("radius", "switch", "a", "b")
MEDIA = "/mnt/step07c"
HOME = "/home/lab"
SOURCE = HOME + "/step07b-r2/wpa_supplicant-2.12"
CLI = HOME + "/step07c-wired-tools/wpa_supplicant-2.12/wpa_supplicant/wpa_cli"
STAGE = HOME + "/step07b-netfilter/stage"
NFT = STAGE + "/usr/sbin/nft"
IPS = {"a": "198.18.10.12", "b": "198.18.10.11"}


def payload(record):
    return record["output"].splitlines()


class Trial:
    def __init__(self, run, label, record, logoff_only=False):
        self.run = run
        self.runtime = Path(json.loads((run / "runtime.json").read_text()))
        self.label = label
        self.logoff_only = logoff_only
        self.base = HOME + f"/step09-{label}"
        self.record = record
        self.consoles = {}
        self.jobs = []
        self.peer_generations = {}
        self.guard_index = 0
        self.bridge = False
        self.link_down = False

    def cmd(self, role, command, expected=0):
        return self.consoles[role].command(command, expected=expected)

    def launch(self, role, job, command):
        pid = f"{self.base}/{job}.pid"
        escaped = shlex.quote(f"echo $$ > {pid}; exec {command}")
        self.cmd(role, f"umask 077; (nohup sudo bash -c {escaped} "
                       f"> {self.base}/{job}.console 2>&1 </dev/null &)")
        self.jobs.append((role, pid))

    def wait_path(self, role, path, kind="-S"):
        self.cmd(role, f"for i in {{1..50}}; do sudo test {kind} {path} && break; sleep .1; done; "
                       f"sudo test {kind} {path}")

    def nft(self, arguments):
        return self.cmd("switch", f"sudo env LD_LIBRARY_PATH={STAGE}/usr/lib/x86_64-linux-gnu {NFT} {arguments}")

    def initialize(self):
        for role in ROLES:
            self.cmd(role, f"umask 077; mkdir -m 700 {self.base}")
        radius = f"{self.base}/radius"
        script = MEDIA + "/freeradius3_wired.sh"
        # Extend only the bounded lifetime of the pre-existing dedicated fixture.
        self.cmd("radius", "! ss -Hlun | grep -q '198.18.20.2:1812'")
        self.cmd("switch", f"! pgrep -f '^/home/lab/step07c-wired-switch/hostapd-2.12.1/hostapd/hostapd '")
        self.cmd("radius", f"sed 's/timeout -k 5 180/timeout -k 5 720/' {script} > {self.base}/radius.sh")
        self.launch("radius", "radius", f"bash {self.base}/radius.sh radius {MEDIA} "
                    f"{radius} {HOME}/step07c-fr-02/install/sbin/radiusd "
                    f"{HOME}/step07c-fr-probe-05 {HOME}/step07c/openssl")
        self.cmd("radius", "for i in {1..30}; do ss -Hlun | grep -q '198.18.20.2:1812' "
                 "&& break; sleep .1; done; ss -Hlun | grep '198.18.20.2:1812'")
        switch = f"{self.base}/nas"
        self.cmd("switch", f"sed 's/timeout -k 5 150/timeout -k 5 720/' {script} > {self.base}/nas.sh")
        self.launch("switch", "nas", f"bash {self.base}/nas.sh switch {MEDIA} "
                    f"{switch} {HOME}/step07c-wired-switch/hostapd-2.12.1/hostapd/hostapd")
        self.wait_path("switch", switch + "/control/lan-a")
        self.wait_path("switch", switch + "/control/lan-b")
        result = self.cmd("switch", f"sudo env LD_LIBRARY_PATH={STAGE}/usr/lib/x86_64-linux-gnu bash "
                          f"{MEDIA}/start_bridge.sh {MEDIA} {self.base}/gate {NFT}", expected=None)
        self.record["bridge_setup"] = result
        self.bridge = self.cmd("switch", "ip link show br-rlab09", expected=None)["status"] == 0
        if result["status"] != 0:
            raise RuntimeError("Bridge setup failed")
        self.record["bridge_ports"] = self.cmd("switch", f"sudo cat {self.base}/gate/ports.json")
        self.start_guard()
        for side in ("a", "b"):
            self.start_peer(side)

    def start_guard(self):
        self.guard_index += 1
        self.launch("switch", f"guard{self.guard_index}",
                    f"env LD_LIBRARY_PATH={STAGE}/usr/lib/x86_64-linux-gnu python3 "
                    f"{MEDIA}/guard.py {self.base}/gate {self.base}/nas/control {NFT}")
        self.wait_path("switch", self.base + "/gate/state.json", "-f")

    def peer_path(self, side):
        return f"{self.base}/endpoint{self.peer_generations[side]}"

    def start_peer(self, side):
        generation = self.peer_generations.get(side, 0) + 1
        self.peer_generations[side] = generation
        path = self.peer_path(side)
        self.launch(side, f"peer{generation}", f"bash {MEDIA}/peer_prepare.sh {MEDIA} {path} "
                    f"{SOURCE} {HOME}/step08-live-{side}/peer.conf")
        self.wait_path(side, f"{path}/control/access0")

    def restart_peer(self, side):
        path = self.peer_path(side)
        pid = f"{self.base}/peer{self.peer_generations[side]}.pid"
        self.cmd(side, f'sudo kill -TERM "$(sudo cat {pid})"')
        self.cmd(side, f"for i in {{1..30}}; do ! sudo test -S {path}/control/access0 && break; "
                       f"sleep .1; done; ! sudo test -S {path}/control/access0")
        self.start_peer(side)

    def state(self):
        lines = payload(self.cmd("switch", f"sudo cat {self.base}/gate/state.json"))
        return json.loads(next(line for line in lines if line.startswith("{")))

    def expect(self, auth, applied, healthy=True):
        for _ in range(12):
            state = self.state()
            if (auth is None or state["nas_authorized"] == auth) and (
                state["applied"], state["healthy"]
            ) == (applied, healthy):
                return state
            time.sleep(0.12)
        raise RuntimeError(f"Unexpected gate state: {state}")

    def permit(self, generation):
        path = self.base + "/gate/permit"
        data = shlex.quote(json.dumps({"epoch": self.state()["epoch"], "generation": generation, "allow": True}))
        self.cmd("switch", f"printf '%s\n' {data} | sudo tee {path}.new >/dev/null "
                           f"&& sudo mv {path}.new {path}.json")

    def control(self, side, command):
        result = self.cmd(side, f"sudo {CLI} -p {self.peer_path(side)}/control -i access0 {command}")
        if "OK" not in payload(result):
            raise RuntimeError(f"{side}: unsuccessful control command {command}")
        return result

    def authenticate(self, side, rearm=False):
        if rearm:
            self.restart_peer(side)
        path = self.peer_path(side)
        record = self.cmd(side, f"sudo {path}/probe {path}/control/access0 accept-live",
                          expected=None)
        self.record.setdefault("authentication", []).append(record)
        if record["status"] != 0:
            raise RuntimeError(f"{side}: EAP success was not observed")

    def traffic(self, label, flags, allow, profile="data", healthy=True):
        entry = self.record.setdefault("cases", {}).setdefault(label, {})
        print(f"Measuring {label}", flush=True)
        entry["gate"] = self.expect(flags, allow, healthy)
        entry["before"] = self.nft("-j list table bridge rlab09")

        def exchange(side):
            marker = self.cmd(side, f"sudo python3 {MEDIA}/send_probes.py {side} {self.label}{label} {profile}")
            if profile == "bypass":
                return {"marker": marker}
            ping = self.cmd(side, f"sudo ping -n -c 1 -W 1 -I access0 {IPS[side]}", expected=None)
            return {"marker": marker, "ping": ping}

        with ThreadPoolExecutor(max_workers=2) as pool:
            entry["endpoints"] = dict(zip(("a", "b"), pool.map(exchange, ("a", "b"))))
        entry["after"] = self.nft("-j list table bridge rlab09")
        if profile == "data":
            for side, result in entry["endpoints"].items():
                if result["ping"]["status"] != (0 if allow else 1):
                    raise RuntimeError(f"{label}: unexpected forwarding result on {side}")

    def disconnect(self, up):
        qmp(self.runtime / "switch.qmp", "set_link", {"name": "as-nic", "up": up})
        self.link_down = not up
        check = f'test "$(cat /sys/class/net/lan-a/carrier)" = {int(up)}'
        self.cmd("switch", f"for i in {{1..20}}; do {check} && break; sleep .1; done; {check}")

    def exercise(self):
        self.traffic("closed", [False, False], False)
        self.traffic("closedbypass", [False, False], False, "bypass")
        self.authenticate("a")
        self.traffic("aonly", [True, False], False)
        self.traffic("aonlybypass", [True, False], False, "bypass")
        self.record["a_logoff"] = self.control("a", "logoff")
        self.expect([False, False], False)
        self.authenticate("b")
        self.traffic("bonly", [False, True], False)
        self.authenticate("a", rearm=True)
        self.traffic("policydeny", [True, True], False)
        generation = self.state()["generation"]
        self.permit(generation)
        self.traffic("allowed", [True, True], True)
        if self.logoff_only:
            self.record["a_logoff_established"] = self.control("a", "logoff")
            self.traffic("logoff", [False, True], False)
            return
        monitor = f"{self.base}/nas/control/lan-a"
        self.cmd("switch", f"sudo mv {monitor} {monitor}.fault")
        try:
            self.traffic("monitorinvalid", [False, False], False, healthy=False)
        finally:
            self.cmd("switch", f"sudo mv {monitor}.fault {monitor}")
        self.traffic("monitorrestored", [True, True], False)
        self.permit(generation)
        self.traffic("oldpermit", [True, True], False)
        self.permit(self.state()["generation"])
        self.traffic("newpermit", [True, True], True)
        self.cmd("switch", f'sudo kill -STOP "$(sudo cat {self.base}/guard{self.guard_index}.pid)"')
        try:
            started = time.monotonic()
            for _ in range(50):
                rules = self.nft("-j list set bridge rlab09 authorized_ports")
                if not any('"elem"' in line for line in payload(rules)):
                    break
                time.sleep(0.1)
            else:
                raise RuntimeError("Stopped refresher retained permission")
            self.record["lease_expired"] = {"elapsed_ms": round((time.monotonic()-started)*1000),
                                            "empty_set": rules}
            self.record["stopped_pings"] = {
                side: self.cmd(side, f"sudo ping -n -c 1 -W 1 -I access0 {IPS[side]}", expected=1)
                for side in ("a", "b")}
        finally:
            # Do not let a stopped guard refresh old state after observation.
            pid = f'$(sudo cat {self.base}/guard{self.guard_index}.pid)'
            self.cmd("switch", f'sudo kill -TERM "{pid}"; sudo kill -CONT "{pid}"', expected=None)

        previous_epoch = self.state()["epoch"]
        self.start_guard()
        for _ in range(20):
            if self.state()["epoch"] != previous_epoch:
                break
            time.sleep(0.1)
        else:
            raise RuntimeError("Refresher epoch did not rotate")
        self.traffic("guardrestarted", [True, True], False)
        self.permit(self.state()["generation"])
        self.expect([True, True], True)
        self.disconnect(False)
        self.traffic("linkdown", None, False)
        self.disconnect(True)
        self.traffic("linkup", None, False)

    def cleanup(self):
        if self.link_down:
            qmp(self.runtime / "switch.qmp", "set_link", {"name": "as-nic", "up": True})
        for role, pid in reversed(self.jobs):
            self.cmd(role, f'if sudo test -s {pid}; then p=$(sudo cat {pid}); '
                     f'if ps -p "$p" -o args= | grep -Fq "{self.base}/"; then '
                     'sudo kill -TERM "$p" 2>/dev/null || true; fi; fi', expected=None)
        if self.bridge:
            self.nft("flush set bridge rlab09 authorized_ports")
            self.cmd("switch", "sudo ip link delete br-rlab09")
            self.nft("delete table bridge rlab09")

    def run_trial(self):
        with ExitStack() as stack:
            for role in ROLES:
                console = Console(self.runtime / f"{role}.serial")
                stack.callback(console.close)
                console.login(self.run / role / "console-password")
                self.consoles[role] = console
            self.record["before_clock"] = {role: measure_clock(console) for role, console in self.consoles.items()}
            try:
                self.initialize()
                self.exercise()
            finally:
                self.record["radius_decisions"] = self.cmd(
                    "radius", f"sudo cat {self.base}/radius/decisions.jsonl", expected=None)
                self.record["nas_events"] = self.cmd(
                    "switch", f"sudo grep -E 'EAP-SUCCESS|IEEE 802.1X: authenticated' "
                    f"{self.base}/nas/hostapd.log", expected=None)
                self.record["cleanup"] = False
                self.cleanup()
                self.record["cleanup"] = True
                self.record["after_clock"] = {role: measure_clock(console) for role, console in self.consoles.items()}
                for console in self.consoles.values():
                    console.send("exit")


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("label")
    parser.add_argument("--logoff-only", action="store_true")
    args = parser.parse_args()
    if not args.label.isalnum():
        parser.error("label must be alphanumeric")
    output = args.run / f"step09-{args.label}.json"
    if output.exists():
        parser.error("choose a new label")
    record = {}
    try:
        Trial(args.run, args.label, record, args.logoff_only).run_trial()
    finally:
        exclusive_json(output, record)


if __name__ == "__main__":
    main()
