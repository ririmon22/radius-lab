#!/usr/bin/env python3
"""Bind an offline DNF transaction plan to exact packages in signed AlmaLinux indexes."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import gzip
import hashlib
import os
import json
from pathlib import Path
import re
import shutil
import subprocess
from xml.etree import ElementTree as ET

from fetch_alma_metadata import BASE, COMMON, REPO, SIGNER, fetch

REPOS = {"labbase": "BaseOS", "labapp": "AppStream"}
ANSI = re.compile(r"\x1b(?:\[[0-?]*[ -/]*[@-~]|\([A-Z])")
ROW = re.compile(r"^\s+(\S+)\s+(x86_64|noarch)\s+(\S+)\s+(labbase|labapp)\s+\d")


def transaction(path):
    result = json.loads(path.read_text())
    text = ANSI.sub("", result["output"])
    count = re.search(r"^Install\s+(\d+)\s+Packages?$", text, re.M)
    if count is None or "Operation aborted." not in text or re.search(r"^Remove\s+\d", text, re.M):
        raise ValueError("expected a DNF dry run with no removals")
    packages = []
    for match in map(ROW.search, text.splitlines()):
        if not match:
            continue
        name, arch, evr, repo = match.groups()
        epoch, sep, version_release = evr.partition(":")
        version, release = (version_release if sep else epoch).split("-", 1)
        packages.append((REPOS[repo], name, arch, epoch if sep else "0", version, release))
    if len(packages) != int(count.group(1)) or len(set(packages)) != len(packages):
        raise ValueError(f"transaction row count mismatch: {len(packages)}")
    return set(packages)


def bind(source, dest, keyring, wanted, repo):
    folder = source / repo / "repodata"
    metadata = folder / "repomd.xml"
    signature = folder / "repomd.xml.asc"
    status = subprocess.check_output(["gpgv", "--keyring", keyring, "--status-fd", "1",
                                      signature, metadata], text=True)
    if not any(line.startswith("[GNUPG:] VALIDSIG ") and line.split()[-1] == SIGNER
               for line in status.splitlines()):
        raise ValueError("unexpected repository key")
    shutil.copytree(folder, dest / repo / "repodata")
    record = ET.parse(metadata).find(f"./{REPO}data[@type='primary']")
    primary = folder / Path(record.find(f"{REPO}location").get("href")).name
    with primary.open("rb") as raw:
        if hashlib.file_digest(raw, "sha256").hexdigest() != record.findtext(f"{REPO}checksum"):
            raise ValueError("primary metadata digest mismatch")
    selected = {}
    with gzip.open(primary, "rb") as stream:
        for _, package in ET.iterparse(stream):
            if package.tag != f"{COMMON}package":
                continue
            version = package.find(f"{COMMON}version").attrib
            key = (repo, package.findtext(f"{COMMON}name"), package.findtext(f"{COMMON}arch"),
                   version["epoch"], version["ver"], version["rel"])
            if key in wanted:
                relative = Path(package.find(f"{COMMON}location").get("href"))
                if relative.is_absolute() or ".." in relative.parts or relative.parts[0] != "Packages":
                    raise ValueError("unexpected repository path")
                if key in selected:
                    raise ValueError("ambiguous package")
                target = dest / repo / relative
                target.parent.mkdir(parents=True, exist_ok=True)
                selected[key] = (f"{BASE}/{repo}/x86_64/os/{relative.as_posix()}", target,
                                 package.findtext(f"{COMMON}checksum"))
            package.clear()
    return selected


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("plan", "metadata", "output", "keyring"):
        parser.add_argument(argument, type=Path)
    args = parser.parse_args()
    wanted = transaction(args.plan)
    if any(name.startswith("openssl") for _, name, *_ in wanted):
        raise ValueError("transaction changes the standard OpenSSL")
    args.output.mkdir(mode=0o700)
    with ThreadPoolExecutor(2) as pool:
        sets = list(pool.map(lambda repo: bind(args.metadata, args.output, args.keyring.resolve(), wanted, repo),
                             REPOS.values()))
    selected = {key: entry for packages in sets for key, entry in packages.items()}
    if set(selected) != wanted:
        raise ValueError(f"unmatched transaction inputs: {sorted(wanted - set(selected))}")
    with ThreadPoolExecutor(8) as pool:
        list(pool.map(lambda entry: fetch(*entry), selected.values()))
    print(f"{len(selected)} exact transaction inputs verified")


if __name__ == "__main__":
    main()
