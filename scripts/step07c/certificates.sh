#!/usr/bin/env bash
# Generate disposable synthetic fixture credentials in a new Git-ignored directory.
set -euo pipefail
umask 077
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)
work=$(realpath -m "${1:?new private output required}")
case "$work" in "$repo/.radius-lab-local/"*) ;; *) exit 2 ;; esac
mkdir -m 700 "$work"
cd "$work"
cp "$repo/config/step07c/openssl-ca.cnf" ca.cnf
mkdir issued
touch index
printf '1000\n' > serial
openssl req -new -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes \
    -keyout ca.key -out ca.pem -subj /CN=Level0-PoC-CA -days 90 -sha256 \
    -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign,cRLSign
issue() {
    local name=$1 subject=$2 extension=$3
    shift 3
    openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes \
        -keyout "$name.key" -out "$name.csr" -subj "/CN=$subject" -sha256
    openssl ca -batch -config ca.cnf -extensions "$extension" -notext \
        -in "$name.csr" -out "$name.pem" "$@"
}
issue server radius.level0.test server
issue valid supplicant-a client
issue valid-b supplicant-b client
issue unregistered supplicant-unregistered client
issue revoked supplicant-a client
issue expired supplicant-a client -startdate 20200101000000Z -enddate 20200102000000Z
openssl ca -batch -config ca.cnf -revoke revoked.pem
openssl ca -batch -config ca.cnf -gencrl -out ca.crl.pem
openssl ocsp -index index -rsigner ca.pem -rkey ca.key -CA ca.pem \
    -issuer ca.pem -cert server.pem -no_nonce -ndays 1 -respout valid.ocsp
openssl ocsp -index index -rsigner ca.pem -rkey ca.key -CA ca.pem \
    -issuer ca.pem -cert server.pem -no_nonce -nmin 1 -respout short-lived.ocsp
openssl ocsp -index index -rsigner ca.pem -rkey ca.key -CA ca.pem \
    -issuer ca.pem -cert unregistered.pem -no_nonce -ndays 1 -respout wrong-target.ocsp
python3 - <<'PYFIXTURE'
from pathlib import Path
import re
import subprocess

report = subprocess.check_output(
    ["openssl", "ocsp", "-respin", "valid.ocsp", "-text", "-noverify"], text=True
)
match = re.search(r"Signature Value:\n((?: +[a-f0-9:]+\n)+)", report)
if not match:
    raise SystemExit("The OCSP response signature was not found")
signature = bytes.fromhex(match[1].replace(":", ""))
der = Path("valid.ocsp").read_bytes()
if der.count(signature) != 1:
    raise SystemExit("The OCSP response signature is ambiguous")
damaged = signature[:-1] + bytes([signature[-1] ^ 1])
Path("bad-signature.ocsp").write_bytes(der.replace(signature, damaged, 1))
PYFIXTURE
openssl ocsp -index index -rsigner ca.pem -rkey ca.key -CA ca.pem \
    -issuer ca.pem -cert server.pem -no_nonce -respout no-next-update.ocsp
openssl rand -hex 32 > radius.secret
cat ca.pem ca.crl.pem > trust-crl.pem
