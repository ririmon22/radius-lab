#!/usr/bin/env python3
"""Download and verify a new set of official image inputs without overwriting a set."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

from lab import run_path

ALMA = "https://repo.almalinux.org/almalinux"
UBUNTU = "https://cloud-images.ubuntu.com/releases"
IMAGES = {
    "alma": (ALMA + "/8/cloud/x86_64/images", "AlmaLinux-8-GenericCloud-latest.x86_64.qcow2",
             "CHECKSUM", "CHECKSUM.asc"),
    "noble": (UBUNTU + "/noble/release", "ubuntu-24.04-server-cloudimg-amd64.img",
              "SHA256SUMS", "SHA256SUMS.gpg"),
    "jammy": (UBUNTU + "/jammy/release", "ubuntu-22.04-server-cloudimg-amd64.img",
              "SHA256SUMS", "SHA256SUMS.gpg"),
}
ALMA_FINGERPRINT = "BC5EDDCADF502C077F1582882AE81E8ACED7258B"


def download(url, path):
    partial = path.with_suffix(path.suffix + ".part")
    subprocess.run(["curl", "--fail", "--silent", "--show-error", "--location",
                    "--proto", "=https", "--proto-redir", "=https", "--retry", "2",
                    "--connect-timeout", "15", "--max-time", "600", "-o", str(partial), url],
                   check=True)
    partial.rename(path)


def main():
    os.umask(0o077)
    root, name = run_path(sys.argv[1]), sys.argv[2]
    base, filename, sums, signature = IMAGES[name]
    folder = root / name
    folder.mkdir(mode=0o700)
    for item in (sums, signature):
        download(f"{base}/{item}", folder / item)
    if name == "alma":
        key = folder / "alma.asc"
        download(ALMA + "/RPM-GPG-KEY-AlmaLinux", key)
        gnupg = folder / "gnupg"
        gnupg.mkdir(mode=0o700)
        info = subprocess.check_output(["gpg", "--homedir", str(gnupg), "--batch",
                                        "--with-colons", "--show-keys", str(key)], text=True)
        primary = re.findall(r"^pub:[^\n]*\nfpr:(?:[^:\n]*:){8}([A-F0-9]+):",
                             info, flags=re.M)
        if ALMA_FINGERPRINT not in primary:
            raise ValueError("AlmaLinux 8 signing primary fingerprint is absent")
        subprocess.run(["gpg", "--homedir", str(gnupg), "--batch", "--import", str(key)],
                       check=True)
        keyring = folder / "alma.gpg"
        subprocess.run(["gpg", "--homedir", str(gnupg), "--batch", "--output",
                        str(keyring), "--export", ALMA_FINGERPRINT], check=True)
    else:
        keyring = Path("/usr/share/keyrings/ubuntu-cloudimage-keyring.gpg")
    status = subprocess.check_output(["gpgv", "--keyring", str(keyring), "--status-fd", "1",
                                      str(folder / signature), str(folder / sums)], text=True)
    valid = [line for line in status.splitlines() if line.startswith("[GNUPG:] VALIDSIG ")]
    if not valid or any(line.startswith(("[GNUPG:] EXPKEYSIG ", "[GNUPG:] EXPSIG ",
                                         "[GNUPG:] REVKEYSIG ")) for line in status.splitlines()):
        raise ValueError("missing current valid signature")
    body = (folder / sums).read_text()
    match = re.findall(r"^(?:SHA256 \(" + re.escape(filename) + r"\) = ([a-fA-F0-9]{64})|"
                       r"([a-fA-F0-9]{64}) [ *]" + re.escape(filename) + r")\s*$",
                       body, flags=re.M)
    if len(match) != 1:
        raise ValueError(f"expected one SHA-256 for {filename}")
    expected = next(value.lower() for value in match[0] if value)
    image = folder / filename
    download(f"{base}/{filename}", image)
    with image.open("rb") as file:
        actual = hashlib.file_digest(file, "sha256").hexdigest()
    if actual != expected:
        raise ValueError(f"SHA-256 mismatch for {filename}")
    image.chmod(0o400)
    ledger = {"name": name, "filename": filename, "url": f"{base}/{filename}",
              "checksum_url": f"{base}/{sums}", "signature_url": f"{base}/{signature}",
              "signature_status": valid, "sha256": actual, "bytes": image.stat().st_size}
    with (folder / "verified.json").open("x") as out:
        json.dump(ledger, out, indent=2)
        out.write("\n")
    print(json.dumps(ledger))


if __name__ == "__main__":
    main()
