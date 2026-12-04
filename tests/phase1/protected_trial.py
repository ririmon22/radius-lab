#!/usr/bin/env python3
"""Verify EAP-TLS and pre-shared MKA on distinct guests through the Switch."""
import argparse
import base64
import os
from pathlib import Path
import re
import shlex
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step11"))
from integration_trial import IntegrationTrial, exclusive_json, run_path
from product_trial import payload


class ProtectedTrial(IntegrationTrial):
    switch_binary = "/home/lab/phase1-switch-sec-01/switch_controller"
    switch_args = "--protected"
    rekey_tree = "/home/lab/phase2-rekey-build-01b/wpa_supplicant"
    ordinary_mka = "/home/lab/phase1-build-01/wpa_supplicant-2.12/wpa_supplicant/wpa_supplicant"

    def configure_eapol(self):
        rules = """create table bridge rlabmka
add chain bridge rlabmka ingress { type filter hook prerouting priority -300; policy accept; }
add rule bridge rlabmka ingress iifname { "lan-a", "lan-b" } ether type 0x888e @ll,120,8 != 5 counter meta broute set 1
"""
        path = self.base + "/broute.nft"
        self.cmd("switch", f"umask 077; printf %s {shlex.quote(rules)} > {path}")
        self.nft(f"-c -f {path}")
        self.nft(f"-f {path}")
        self.broute = True
        self.cmd("switch", "sudo ip link set br-rlab10 type bridge group_fwd_mask 8")

    def cleanup(self):
        try:
            super().cleanup()
        finally:
            if getattr(self, "broute", False):
                self.nft("delete table bridge rlabmka")

    def protected_udp(self, side, local, peer):
        interface = self.record[f"if_{side}"]
        setup = ("import socket; s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); "
                 f"s.setsockopt(socket.SOL_SOCKET,socket.SO_BINDTODEVICE,{interface.encode() + bytes(1)!r}); "
                 "s.settimeout(6); ")
        marker = f"RLAB-MACSEC-{self.label}".encode()
        server = (setup + f"s.bind(('198.18.30.{local}',40101)); print('ready'); "
                  f"d, addr=s.recvfrom(256); assert d == {marker!r}; s.sendto(d,addr); "
                  "print('application received')")
        client = (setup + f"s.bind(('198.18.30.{local}',0)); "
                  f"s.sendto({marker!r},('198.18.30.{peer}',40101)); "
                  f"d, addr=s.recvfrom(256); assert d == {marker!r} and addr == ('198.18.30.{peer}',40101); "
                  "print('application reply received')")
        return server, client

    def rekey(self):
        source = Path(__file__).resolve().parents[1] / "step11" / "continuous_probe.py"
        encoded = base64.b64encode(source.read_bytes()).decode()
        for side in ("a", "b"):
            path = self.base + "/continuous-secure.py"
            self.cmd(side, f"printf %s {encoded} | base64 -d > {path}")
            self.launch(side, "stream", f"python3 {path} {side} {self.label} 16 "
                        f"{self.record[f'if_{side}']} 198.18.30.")
        time.sleep(7)
        result = self.cmd("a", f"sudo {self.rekey_tree}/wpa_cli -p {self.base}/mka-control "
                          "-i access0 raw RLAB_MKA_REKEY")
        if "OK" not in payload(result):
            raise RuntimeError("MKA rekey request was rejected")
        self.record["rekey_requested"] = result
        time.sleep(12)
        for side in ("a", "b"):
            self.record[f"stream_{side}"] = self.cmd(
                side, f"grep --color=never '^{{' {self.base}/stream.console")

    def exercise(self):
        self.configure_eapol()
        self.record["group_mask"] = self.cmd("switch", "cat /sys/class/net/br-rlab10/bridge/group_fwd_mask")
        time.sleep(15)
        self.exchange("initial", False)
        for side in ("a", "b"):
            self.record[f"auth_{side}"] = self.authenticate_product(side)
        self.exchange("plain", False, self.status(True, "admission_a=allow admission_b=allow"))
        for side in ("a", "b"):
            config = self.base + "/mka.conf"
            binary = self.ordinary_mka
            if side == "a" and self.mode == "rekey":
                binary = self.rekey_tree + "/wpa_supplicant"
                self.cmd(side, f"sudo install -m 600 /dev/null {config} && "
                         f"(printf 'ctrl_interface={self.base}/mka-control\\n'; "
                         f"sudo cat /mnt/step07c/mka.conf) | sudo tee {config} >/dev/null")
            else:
                self.cmd(side, f"sudo install -m 600 /mnt/step07c/mka.conf {config}")
            self.launch(side, "mka", f"{binary} -D macsec_linux -i access0 -c {config}")
        for side in ("a", "b"):
            self.record[f"sa_{side}"] = self.cmd(side, """for i in {1..30}; do
              if sudo ip macsec show | awk '
                /^[[:space:]]+TXSC:/ {direction="tx"}
                /^[[:space:]]+RXSC:/ {direction="rx"}
                /^[[:space:]]+[0-3]: PN .*state on/ {n[direction]++}
                END {if(n["tx"] && n["rx"]) {print "active TX/RX=" n["tx"] "/" n["rx"]; exit 0}; exit 1}'
              then exit_status=0; break; fi
              sleep 1
            done; test "${exit_status:-1}" = 0""".replace("do\n", "do ").replace("\n            done", "; done"))
        for side, suffix in (("a", 11), ("b", 12)):
            result = self.cmd(side, "ip -o link show type macsec")
            line = next(line for line in payload(result) if "@access0:" in line)
            interface = line.split()[1].split("@")[0]
            if not re.fullmatch(r"[a-zA-Z0-9_-]+", interface):
                raise ValueError("Unexpected SecY interface")
            self.record[f"if_{side}"] = interface
            self.cmd(side, f"sudo ip addr add 198.18.30.{suffix}/24 dev {interface}")
        for side, suffix in (("a", 12), ("b", 11)):
            interface = self.record[f"if_{side}"]
            self.record[f"protected_{side}"] = self.cmd(
                side, f"sudo ping -n -I {interface} -c 2 -W 2 198.18.30.{suffix}")
        for sender, receiver, src, dst in (("a", "b", 11, 12), ("b", "a", 12, 11)):
            server, _ = self.protected_udp(receiver, dst, src)
            _, client = self.protected_udp(sender, src, dst)
            job = f"udp{sender}"
            self.launch(receiver, job, "python3 -u -c " + shlex.quote(server))
            self.cmd(receiver, f"for i in {{1..20}}; do grep -Fxq ready {self.base}/{job}.console "
                     "&& break; sleep .1; done; "
                     f"grep -Fx ready {self.base}/{job}.console")
            self.record[f"udp_{sender}"] = self.cmd(sender, "sudo python3 -c " + shlex.quote(client))
            self.record[f"udp_received_{receiver}"] = self.cmd(
                receiver, f"grep -Fx 'application received' {self.base}/{job}.console")
        for side in ("a", "b"):
            self.record[f"eap_after_{side}"] = self.observe(side, "status", "authentication=", "success")
        if self.mode == "rekey":
            self.rekey()
        self.record["secure_nft"] = self.nft("-j list table bridge rlab10")
        self.record["eapol_demux"] = self.nft("-j list table bridge rlabmka")
        self.exchange("nofallback", False, self.status(True))


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("label")
    parser.add_argument("--rekey", action="store_true")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-zA-Z0-9]{1,15}", args.label):
        parser.error("use a short alphanumeric label")
    out = args.run / f"phase1-{args.label}.json"
    if out.exists():
        parser.error("choose a new label")
    record = {}
    try:
        ProtectedTrial(args.run, args.label, record, "rekey" if args.rekey else "allow").run_trial()
    finally:
        exclusive_json(out, record)


if __name__ == "__main__":
    main()
