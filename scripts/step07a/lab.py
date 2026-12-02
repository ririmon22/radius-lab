#!/usr/bin/env python3
"""Prepare, start, stop and restore the four isolated STEP 07-A guests."""
import argparse
from contextlib import contextmanager
import fcntl
import hashlib
import json
import os
from pathlib import Path
import secrets
import shutil
import socket
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
CONFIG = ROOT / "config" / "step07a"
LOCAL = ROOT / ".radius-lab-local"
NODES = json.loads((CONFIG / "nodes.json").read_text())


def call(*args, **kwargs):
    return subprocess.run(args, check=True, **kwargs)


def image_info(path, chain=False):
    args = ["qemu-img", "info", "--output=json"]
    if chain:
        args.append("--backing-chain")
    return json.loads(subprocess.check_output([*args, path], text=True))


def sha256(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def exclusive_json(path, value):
    with path.open("x") as file:
        json.dump(value, file, indent=2)
        file.write("\n")


def network_config(node):
    config = {"version": 1, "config": []}
    for link in node["links"]:
        addr = link.get("address")
        subnets = [{"type": "static", "address": addr}] if addr else [{"type": "manual"}]
        config["config"].append({"type": "physical", "name": link["name"],
                                 "mac_address": link["mac"], "subnets": subnets})
    # JSON is valid YAML and avoids interpolating network data in a shell.
    return config


def prepare(run, ledgers):
    run.mkdir(mode=0o700)
    bases = {}
    for ledger in ledgers:
        ledger = ledger.resolve()
        entry = json.loads(ledger.read_text())
        filename = entry["filename"]
        if Path(filename).name != filename:
            raise ValueError("invalid image filename")
        image = ledger.parent / filename
        if image.is_symlink() or stat_writable(image) or sha256(image) != entry["sha256"]:
            raise ValueError(f"base permissions or checksum mismatch: {image}")
        info = image_info(image)
        if info["format"] != "qcow2" or info.get("backing-filename"):
            raise ValueError(f"expected standalone qcow2 image: {image}")
        bases[entry["name"]] = (image, info, entry["sha256"])

    manifest = {}
    for name, spec in NODES.items():
        folder = run / name
        folder.mkdir(mode=0o700)
        image, info, digest = bases[spec["base"]]
        limit = spec["disk"] * 1024**3
        if info["virtual-size"] > limit:
            raise ValueError(f"base exceeds disk size limit for {name}")
        overlay = folder / "disk.qcow2"
        call("qemu-img", "create", "-f", "qcow2", "-F", "qcow2", "-b", str(image), str(overlay))
        if info["virtual-size"] < limit:
            call("qemu-img", "resize", str(overlay), f'{spec["disk"]}G')
        secret = secrets.token_urlsafe(24)
        with (folder / "console-password").open("x") as file:
            file.write(secret + "\n")
        password_hash = subprocess.check_output(["openssl", "passwd", "-6", "-stdin"],
                                                input=secret + "\n", text=True).strip()
        hostname = f"rlab-{name}"
        data = (CONFIG / "user-data.yaml.in").read_text()
        (folder / "user-data").write_text(data.replace("@HOST@", hostname)
                                         .replace("@PASSWORD_HASH@", password_hash))
        (folder / "meta-data").write_text(f"instance-id: rlab-{run.name}-{name}\n"
                                         f"local-hostname: {hostname}\n")
        exclusive_json(folder / "network-config", network_config(spec))
        call("cloud-localds", "--network-config", str(folder / "network-config"),
             str(folder / "seed.iso"), str(folder / "user-data"), str(folder / "meta-data"))
        manifest[name] = {"chain": image_info(overlay, chain=True), "base_path": str(image),
                          "base_sha256": digest}
    exclusive_json(run / "prepared.json", manifest)


def stat_writable(path):
    return bool(path.stat().st_mode & 0o0222)


@contextmanager
def locked(run):
    with (run / "lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def read_json_line(stream):
    line = stream.readline()
    if not line:
        raise EOFError("QMP closed")
    return json.loads(line)


def qmp(path, operation, arguments=None):
    with socket.socket(socket.AF_UNIX) as peer:
        peer.settimeout(8)
        peer.connect(str(path))
        with peer.makefile("rwb") as stream:
            if "QMP" not in read_json_line(stream):
                raise ValueError("missing QMP greeting")
            for command, parameters in (("qmp_capabilities", None), (operation, arguments)):
                request = {"execute": command, "id": command}
                if parameters is not None:
                    request["arguments"] = parameters
                stream.write(json.dumps(request).encode() + b"\n")
                stream.flush()
                while True:
                    reply = read_json_line(stream)
                    if reply.get("id") == command:
                        break
                if "error" in reply:
                    raise RuntimeError(reply["error"])
            return reply["return"]


def alive(pid):
    try:
        return Path(f"/proc/{pid}/stat").read_text().split(") ", 1)[1][0] != "Z"
    except FileNotFoundError:
        return False


def wait_until(predicate, seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if predicate():
            return
        time.sleep(0.2)
    raise TimeoutError("condition did not become true")


def launch(run, nodes=NODES, bundle=None):
    if not (run / "prepared.json").is_file():
        raise ValueError("run is not prepared")
    with locked(run):
        if (run / "runtime.json").exists():
            raise ValueError("run already used; restore into a new directory before starting")
        runtime = Path(tempfile.mkdtemp(prefix="rlab07a-"))
        exclusive_json(run / "runtime.json", str(runtime))
        for name in NODES:
            if name in nodes:
                launch_node(run, runtime, name, run / name, bundle)


def launch_node(run, runtime, name, record, bundle=None):
    spec = NODES[name]
    folder = run / name
    args = ["qemu-system-x86_64", "-name", f"rlab07a-{name}", "-machine", "q35,accel=kvm",
            "-cpu", "host", "-smp", str(spec["cpus"]), "-m", str(spec["memory"]),
            "-display", "none", "-monitor", "none", "-nic", "none",
            "-rtc", "base=utc,clock=host", "-daemonize", "-pidfile", str(folder / "pid"),
            "-qmp", f"unix:{runtime}/{name}.qmp,server=on,wait=off",
            "-chardev", f"socket,id=serial0,path={runtime}/{name}.serial,server=on,wait=off,"
            f"logfile={record}/serial.log,logappend=off",
            "-serial", "chardev:serial0",
            "-drive", f"file={folder}/disk.qcow2,if=virtio,format=qcow2",
            "-drive", f"file={folder}/seed.iso,media=cdrom,format=raw,readonly=on"]
    if bundle is not None:
        args += ["-drive", f"file={bundle},media=cdrom,format=raw,readonly=on"]
    for link in spec["links"]:
        link_id = link["socket"]
        endpoint = f"{runtime}/{link_id}.sock"
        server = "on" if name == "switch" else "off"
        netdev = f"stream,id={link_id},server={server},addr.type=unix,addr.path={endpoint}"
        if server == "off":
            netdev += ",reconnect-ms=1000"
        args += ["-netdev", netdev, "-device",
                 f'virtio-net-pci,id={link_id}-nic,netdev={link_id},mac={link["mac"]}']
        if server == "on":
            args += ["-object", f"filter-dump,id=cap-{link_id},netdev={link_id},"
                     f"file={folder}/{link_id}.pcap,maxlen=4096"]
    exclusive_json(record / "qemu-command.json", args)
    with (record / "qemu.stderr").open("x") as errors:
        call(*args, stderr=errors)
    wait_until(lambda: (runtime / f"{name}.qmp").is_socket(), 10)
    if not qmp(runtime / f"{name}.qmp", "query-kvm")["enabled"]:
        raise RuntimeError(f"KVM is not enabled for {name}")
    if name == "switch":
        wait_until(lambda: all((runtime / f"{name}.sock").is_socket()
                               for name in ("as", "bs", "sr")), 10)
    print(f"{name}: KVM running", flush=True)

def recorded_pid(folder):
    path = folder / "pid"
    return int(path.read_text()) if path.exists() else None


def stop(run):
    with locked(run):
        runtime = Path(json.loads((run / "runtime.json").read_text()))
        pids = []
        for name in NODES:
            endpoint = runtime / f"{name}.qmp"
            pid = recorded_pid(run / name)
            if endpoint.is_socket() and pid is not None and alive(pid):
                if qmp(endpoint, "query-name") != {"name": f"rlab07a-{name}"}:
                    raise ValueError(f"unexpected QMP target for {name}")
                qmp(endpoint, "system_powerdown")
                pids.append(pid)
        wait_until(lambda: all(not alive(pid) for pid in pids), 180)
        for name in NODES:
            if (runtime / f"{name}.qmp").is_socket():
                raise RuntimeError(f"QMP socket remains for {name}")
            image_info(run / name / "disk.qcow2", chain=True)
        exclusive_json(run / "stopped.json", {"pids": pids, "successful": True})
        print("all launched guests stopped normally", flush=True)


def cycle(run, name, record_name):
    """Gracefully disconnect one client while retaining the server and captures."""
    if name == "switch":
        raise ValueError("cycle is restricted to an endpoint")
    with locked(run):
        runtime = Path(json.loads((run / "runtime.json").read_text()))
        endpoint = runtime / f"{name}.qmp"
        pid = recorded_pid(run / name)
        if pid is None or not alive(pid) or qmp(endpoint, "query-name") != {"name": f"rlab07a-{name}"}:
            raise ValueError("client is not running")
        record = run / record_name
        record.mkdir(mode=0o700)
        qmp(endpoint, "system_powerdown")
        wait_until(lambda: not alive(pid) and not endpoint.exists(), 60)
        print(f"{name}: stopped; listener remains active", flush=True)
        return runtime, record


def resume(run, name, record_name):
    if name == "switch":
        raise ValueError("resume is restricted to an endpoint")
    with locked(run):
        runtime = Path(json.loads((run / "runtime.json").read_text()))
        if (runtime / f"{name}.qmp").exists() or (run / "stopped.json").exists():
            raise ValueError("endpoint must be stopped and other guests running")
        record = run / record_name
        if not record.is_dir():
            raise ValueError("missing stop record")
        launch_node(run, runtime, name, record)


def restore(source, destination):
    with locked(source):
        if not (source / "stopped.json").is_file():
            raise ValueError("source must have a successful stop record")
        manifest = json.loads((source / "prepared.json").read_text())
        destination.mkdir(mode=0o700)
        for name, entry in manifest.items():
            base = Path(entry["base_path"])
            if sha256(base) != entry["base_sha256"]:
                raise ValueError("base was modified")
            folder = destination / name
            folder.mkdir(mode=0o700)
            for filename in ("disk.qcow2", "seed.iso", "console-password"):
                shutil.copyfile(source / name / filename, folder / filename)
            if sha256(folder / "disk.qcow2") != sha256(source / name / "disk.qcow2"):
                raise ValueError("restored overlay digest mismatch")
            entry["chain"] = image_info(folder / "disk.qcow2", chain=True)
            entry["restored_overlay_sha256"] = sha256(folder / "disk.qcow2")
        exclusive_json(destination / "prepared.json", manifest)


def run_path(value):
    path = Path(value).resolve()
    if not path.is_relative_to(LOCAL.resolve()) or path == LOCAL.resolve():
        raise ValueError("run directory must be within the ignored local storage")
    return path


def record_name(value):
    if not value or Path(value).name != value or value in (".", ".."):
        raise ValueError("invalid record name")
    return value


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    setup = sub.add_parser("prepare")
    setup.add_argument("run", type=run_path)
    setup.add_argument("ledgers", type=Path, nargs=3)
    start = sub.add_parser("start")
    start.add_argument("run", type=run_path)
    start.add_argument("--nodes", nargs="+", choices=NODES)
    start.add_argument("--bundle", type=run_path)
    sub.add_parser("stop").add_argument("run", type=run_path)
    for verb in ("disconnect", "reconnect"):
        endpoint = sub.add_parser(verb)
        endpoint.add_argument("run", type=run_path)
        endpoint.add_argument("node", choices=("a", "b", "radius"))
        endpoint.add_argument("record", type=record_name)
    recovery = sub.add_parser("restore")
    recovery.add_argument("source", type=run_path)
    recovery.add_argument("destination", type=run_path)
    args = parser.parse_args()
    if args.command == "prepare":
        prepare(args.run, args.ledgers)
    elif args.command == "start":
        if args.nodes and "switch" not in args.nodes:
            parser.error("the Switch listener must be started")
        if args.bundle and (not args.bundle.is_file() or "," in str(args.bundle)):
            parser.error("bundle must be an existing local ISO without commas in its path")
        launch(args.run, args.nodes or NODES, args.bundle)
    elif args.command == "stop":
        stop(args.run)
    elif args.command == "disconnect":
        cycle(args.run, args.node, args.record)
    elif args.command == "reconnect":
        resume(args.run, args.node, args.record)
    else:
        restore(args.source, args.destination)


if __name__ == "__main__":
    main()
