#!/usr/bin/env python3
"""Stage signed AlmaLinux 8 indexes for offline DNF dependency resolution."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import re
import subprocess
from xml.etree import ElementTree as ET

BASE = "https://repo.almalinux.org/almalinux/8"
SIGNER = "BC5EDDCADF502C077F1582882AE81E8ACED7258B"
REPO = "{http://linux.duke.edu/metadata/repo}"
COMMON = "{http://linux.duke.edu/metadata/common}"


def fetch(url, output, checksum=None):
    subprocess.run(["curl", "-fLsS", "--proto", "=https", "--proto-redir", "=https",
                    "--connect-timeout", "15", "--max-time", "180", "-o", output, url], check=True)
    if checksum is not None:
        if not re.fullmatch(r"[0-9a-f]{64}", checksum):
            raise ValueError("expected SHA-256 from signed metadata")
        with output.open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != checksum:
                raise ValueError(f"checksum mismatch: {output.name}")


def stage(directory, distro_repo, keyring):
    url = f"{BASE}/{distro_repo}/x86_64/os"
    folder = directory / distro_repo / "repodata"
    folder.mkdir(mode=0o700, parents=True)
    metadata = folder / "repomd.xml"
    signature = folder / "repomd.xml.asc"
    fetch(f"{url}/repodata/repomd.xml", metadata)
    fetch(f"{url}/repodata/repomd.xml.asc", signature)
    result = subprocess.check_output(["gpgv", "--keyring", keyring, "--status-fd", "1",
                                      signature, metadata], text=True)
    signatures = [line.split() for line in result.splitlines()
                  if line.startswith("[GNUPG:] VALIDSIG ")]
    if not signatures or any(line[-1] != SIGNER for line in signatures):
        raise ValueError("unexpected AlmaLinux repository key")
    (directory / f"{distro_repo}-signature.log").write_text(result)
    types = {"primary", "filelists", "other", "modules", "group", "updateinfo"}
    tasks = []
    for entry in ET.parse(metadata).findall(f"{REPO}data"):
        if entry.attrib["type"] not in types:
            continue
        relative = Path(entry.find(f"{REPO}location").attrib["href"])
        if relative.parent != Path("repodata"):
            raise ValueError("unexpected metadata path")
        tasks.append((f"{url}/{relative.as_posix()}", folder / relative.name,
                      entry.findtext(f"{REPO}checksum")))
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(lambda args: fetch(*args), tasks))


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("keyring", type=Path)
    args = parser.parse_args()
    args.folder.mkdir(mode=0o700)
    with ThreadPoolExecutor(2) as pool:
        list(pool.map(lambda repo: stage(args.folder, repo, args.keyring.resolve()),
                      ("BaseOS", "AppStream")))


if __name__ == "__main__":
    main()
