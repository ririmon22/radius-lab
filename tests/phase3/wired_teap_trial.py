#!/usr/bin/env python3
"""Run an isolated wired TEAP trial using the Phase 0 admission harness."""
import argparse
import base64
import os
from pathlib import Path
import re
import shlex
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step10"))
from admission_trial import AdmissionTrial, exclusive_json, run_path


def guest_python(source):
    encoded = base64.b64encode(source.encode()).decode("ascii")
    return shlex.quote(f"import base64; exec(base64.b64decode({encoded!r}))")


class WiredTeapTrial(AdmissionTrial):
    phase4 = False
    phase5 = False
    switch_binary = "/home/lab/phase2-switch-init-01/switch_controller"

    def start_radius(self):
        work = self.base + "/radius"
        prior = ("/home/lab/phase4-loop-01-accept/raddb" if self.phase4 else
                 "/home/lab/teap13-accept-03/raddb")
        policy = Path(__file__).resolve().parents[2] / "config/step10/radius-admission-post-auth.conf.example"
        encoded = base64.b64encode(policy.read_bytes()).decode("ascii")
        self.cmd("radius", f"! ss -Hlun | grep -q '198.18.20.2:1812' && "
                 f"sudo install -d -m 700 {work} && sudo cp -a {prior} {work}/raddb && "
                 f"sudo cp /home/lab/step09-trial08/radius/raddb/clients.conf {work}/raddb/clients.conf")
        site = work + "/raddb/sites-enabled/teap"
        # The existing authenticated NAS secrets remain in the private guest file.
        setup = r'''from base64 import b64decode
from pathlib import Path
import sys

site = Path(sys.argv[1])
policy = b64decode(sys.argv[2]).decode()
text = site.read_text().replace("ipaddr = 127.0.0.1", "ipaddr = 198.18.20.2")
text = text.replace("port = 18130", "port = 1812")
text = text.replace('== "supplicant-a") {', '== "supplicant-a" || '
                    '&TLS-Client-Cert-Common-Name == "supplicant-b") {')
block = " authenticate {\n  eap\n }\n}"
assert text.count(block) == 2
text = text.replace(block, block[:-1] + " post-auth {\n" + policy +
                    "\n  teap_outcome\n  Post-Auth-Type REJECT {\n   teap_outcome\n  }\n }\n}", 1)
(site.parent.parent / "mods-enabled" / "teap_outcome").write_text(
    'linelog teap_outcome {\n filename = "' + str(site.parent.parent.parent / "outcomes.log") +
    '"\n format = "radius-outcome=%{reply:Packet-Type} nas=%{request:NAS-Identifier}"\n}\n')
site.write_text(text)
'''
        self.cmd("radius", f"sudo python3 -c {guest_python(setup)} {site} {encoded}")
        radius = "/home/lab/teap13-radius/install/sbin/radiusd"
        environment = "OPENSSL_CONF=/mnt/rlab-teap/openssl-policy.cnf"
        if self.phase4:
            radius = "/home/lab/phase4-radius-01/install/sbin/radiusd"
            environment = ("OPENSSL_CONF=/mnt/rlab-phase4/openssl-policy.cnf "
                           "RLAB_TEAP_EVIDENCE_SERVER=/mnt/rlab-phase4/wired.registry")
        if self.phase5:
            radius = "/home/lab/phase5-radius-01/install/sbin/radiusd"
            self.cmd("radius", f"sudo sed -i 's|^prefix = /home/lab/phase4-radius-01/install$|"
                     f"prefix = /home/lab/phase5-radius-01/install|' {work}/raddb/radiusd.conf && "
                     f"sudo grep -qx 'prefix = /home/lab/phase5-radius-01/install' {work}/raddb/radiusd.conf")
            journal = work + "/generations"
            self.cmd("radius", f"printf '0\n' | sudo tee {journal} >/dev/null && sudo chmod 600 {journal}")
            environment += f" RLAB_TEAP_PHASE5_JOURNAL={journal}"
        command = f"env {environment} {radius} -f -l stdout -d {work}/raddb"
        if getattr(self, "trace_radius", False):
            command = f"env {environment} {radius} -f -xx -l stdout -d {work}/raddb"
            selected = r"/Phase 4: Evidence (accepted|rejected)|Phase 5: (pair|second binding)|(eap_teap: ERROR|Phase 2: (Crypto-Binding|Peer did not send|Peer sent|Received Error|Unexpected|Internal|Sent))|Sent Access-(Reject|Accept|Challenge)|EAP code [0-9]/ {print; fflush()}"
            command = f"exec {command} > >(awk {shlex.quote(selected)}) 2>&1"
            command = "bash -c " + shlex.quote(command)
        self.launch("radius", "radius", command)

    def start_peer(self, side):
        self.peer_generations[side] = 1
        path = self.peer_path(side)
        prior = f"/home/lab/step08-live-{side}/peer.conf"
        setup = r'''from pathlib import Path
import sys

prior, work = map(Path, sys.argv[1:3])
text = prior.read_text()
text = text.replace("eap=TLS", "eap=TEAP")
assert "eap=TEAP" in text and "disabled=1" in text and "ocsp=2" in text
lines = []
for line in text.splitlines():
    key, _, value = line.strip().partition("=")
    if key == "ctrl_interface":
        line = f"ctrl_interface={work}/control"
    lines.append(line)
    if key in {"ca_cert", "client_cert", "private_key", "domain_match", "ocsp"}:
        lines.append(f" {key}2={value}")
    if key == "phase1":
        lines.append(f' phase2="auth=TLS {value.strip(chr(34))}"')
(work / "peer.conf").write_text("\n".join(lines) + "\n")
'''
        self.cmd(side, f"sudo install -d -m 700 {path} && "
                 f"sudo python3 -c {guest_python(setup)} {prior} {path} && sudo chmod 600 {path}/peer.conf")
        tree = ("/home/lab/teap13-wired-fault-a-r3" if self.mode == "binding-reject" and side == "a"
                else "/home/lab/teap13-wired-peer-r3/wpa_supplicant-2.12")
        environment = "OPENSSL_CONF=/mnt/step07c/openssl-policy.cnf"
        if self.phase4:
            tree = "/home/lab/phase4-wired-peer-01/wpa_supplicant-2.12"
            registry = "peer-bad.registry" if self.mode == "evidence-reject" and side == "a" else "peer.registry"
            environment += f" RLAB_TEAP_EVIDENCE_PEER=/home/lab/phase4-local-01/{registry}"
        if self.phase5:
            tree = self.kay_tree
            journal = path + "/generations"
            floor = "18446744073709551615\n" if side == "a" and self.mode == "unreceived" else ""
            self.cmd(side, f"printf '0\n{floor}' | sudo tee {journal} >/dev/null && sudo chmod 600 {journal}")
            environment += (f" RLAB_TEAP_PHASE5_PEER_JOURNAL={journal}"
                            f" RLAB_TEAP_PHASE5_PAIR={self.pair_id}"
                            f" RLAB_TEAP_CAK_PUBLISH={self.base}/kay/cak.sock")
        wpa = tree + "/wpa_supplicant/wpa_supplicant"
        command = f"env {environment} {wpa} -D wired -i access0 -c {path}/peer.conf"
        if self.phase5 and getattr(self, "trace_radius", False):
            selected = r"!/hexdump/ && /CTRL-EVENT-EAP-(FAILURE|SUCCESS|METHOD)|EAP-TEAP: .*([Ii]ntermediate|Crypto-Binding|Result|crypto binding)|EAP-TEAP: (Invalid|Missing|TLS processing failed|No recognized|Server rejected|EAP authentication|Protected Result|Authentication failed|Unexpected|.*did not match)/ {print; fflush()}"
            command = "bash -c " + shlex.quote(f"exec {command} -d > >(awk {shlex.quote(selected)}) 2>&1")
        self.launch(side, "peer1", command)
        self.wait_path(side, path + "/control/access0")

    def authenticate(self, side):
        self.control(side, "enable_network 0")
        path = self.peer_path(side)
        cli = f"sudo /home/lab/teap13-wired-peer-r3/wpa_supplicant-2.12/wpa_supplicant/wpa_cli -p {path}/control -i access0"
        self.record[f"auth_{side}"] = self.cmd(
            side, f'for i in {{1..60}}; do v=$({cli} status verbose); '
            'grep -qx "EAP state=SUCCESS" <<< "$v" && break; sleep .2; done; '
            'grep -qx "EAP state=SUCCESS" <<< "$v" && '
            'grep -qx "selectedMethod=55 (EAP-TEAP)" <<< "$v" && '
            'grep -qx "eap_tls_version=TLSv1.3" <<< "$v" && '
            'grep -qx "EAP TLS cipher=TLS_AES_128_GCM_SHA256" <<< "$v" && '
            'grep -E "^(EAP state|selectedMethod|eap_tls_version|EAP TLS cipher|EAP-TEAP Phase 2 method)=" <<< "$v"')


    def exercise(self):
        if self.mode == "allow":
            super().exercise()
            if self.phase4:
                self.record["evidence_accept"] = self.cmd(
                    "radius", f"test $(grep -c 'Phase 4: Evidence accepted' {self.base}/radius.console) -eq 2")
            return
        self.exchange("initial", False)
        self.authenticate("b")
        self.status(False, "admission_a=unknown admission_b=allow")
        self.control("a", "enable_network 0")
        log = self.base + "/peer1.console"
        marker = "" if self.phase4 else f"grep -F 'RLAB test: corrupted Compound MAC' {log} && "
        self.record["peer_reject_a"] = self.cmd(
            "a", f"for i in {{1..60}}; do grep -q 'CTRL-EVENT-EAP-FAILURE' {log} && break; "
            f"sleep .2; done; {marker}"
            f"grep -F 'CTRL-EVENT-EAP-FAILURE' {log} && ! grep -q 'CTRL-EVENT-EAP-SUCCESS' {log}")
        if self.phase4:
            self.record["evidence_reject"] = self.cmd(
                "radius", f"grep -F 'Phase 4: Evidence rejected' {self.base}/radius.console")
        case = "evidencereject" if self.phase4 else "bindingreject"
        self.exchange(case, False, self.status(False, "admission_a=unknown admission_b=allow"))
        self.record["radius_reject"] = self.cmd(
            "radius", f"sudo grep -Fx 'radius-outcome=Access-Reject nas=phase0-lan-a' {self.base}/radius/outcomes.log")
        self.record["nas_reject"] = self.cmd(
            "switch", f"sudo grep -F 'lan-a: CTRL-EVENT-EAP-FAILURE2' {self.base}/nas/hostapd.log")
        time.sleep(65)
        self.record["no_success_after_65s"] = self.cmd("a", f"! grep -q 'CTRL-EVENT-EAP-SUCCESS' {log}")
        self.exchange("aftertimeout", False, self.status(False, "accepted_a=0"))


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("label")
    parser.add_argument("--phase4", action="store_true")
    reject = parser.add_mutually_exclusive_group()
    reject.add_argument("--binding-reject", action="store_true")
    reject.add_argument("--evidence-reject", action="store_true")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-zA-Z0-9]{1,15}", args.label):
        parser.error("use a short alphanumeric label")
    if (args.evidence_reject and not args.phase4) or (args.phase4 and args.binding_reject):
        parser.error("--evidence-reject requires --phase4, which excludes --binding-reject")
    phase = 4 if args.phase4 else 3
    out = args.run / f"phase{phase}-wired-{args.label}.json"
    if out.exists():
        parser.error("choose a new label")
    record = {}
    try:
        mode = ("evidence-reject" if args.evidence_reject else
                "binding-reject" if args.binding_reject else "allow")
        trial = WiredTeapTrial(args.run, args.label, record, mode)
        trial.phase4 = args.phase4
        trial.run_trial()
    finally:
        exclusive_json(out, record)


if __name__ == "__main__":
    main()
