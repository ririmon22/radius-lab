#!/usr/bin/env bash
# Extend only a private copy of the STEP 07-C synthetic CA fixture.
set -euo pipefail
umask 077
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)
original=$(realpath "${1:?existing synthetic STEP 07-C CA directory required}")
target=$(realpath -m "${2:?new private fixture directory required}")
for path in "$original" "$target"; do
    case "$path" in "$repo/.radius-lab-local/"*) ;; *) exit 2 ;; esac
done
mkdir -m 700 "$target"
cp -a "$original"/. "$target"/
cd "$target"
openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes \
    -keyout expired-server.key -out expired-server.csr -subj /CN=radius.level0.test -sha256
openssl ca -batch -config ca.cnf -extensions server -notext \
    -startdate 20200101000000Z -enddate 20200102000000Z -in expired-server.csr -out expired-server.pem
openssl ocsp -index index -rsigner ca.pem -rkey ca.key -CA ca.pem \
    -issuer ca.pem -cert expired-server.pem -no_nonce -ndays 1 -respout expired-server.ocsp
openssl ca -batch -config ca.cnf -revoke server.pem
openssl ocsp -index index -rsigner ca.pem -rkey ca.key -CA ca.pem \
    -issuer ca.pem -cert server.pem -no_nonce -ndays 1 -respout revoked-server.ocsp
openssl ca -batch -config ca.cnf -gencrl -crl_lastupdate 20200101000000Z \
    -crl_nextupdate 20200102000000Z -out expired.crl.pem
cat ca.pem expired.crl.pem > expired-trust-crl.pem
openssl req -new -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes \
    -keyout other-ca.key -out other-ca.pem -subj /CN=STEP08-Untrusted-CA -days 5 -sha256 \
    -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign,cRLSign
openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes \
    -keyout untrusted.key -out untrusted.csr -subj /CN=supplicant-a -sha256
openssl x509 -req -in untrusted.csr -CA other-ca.pem -CAkey other-ca.key \
    -set_serial 100 -days 3 -sha256 -extfile ca.cnf -extensions client -out untrusted.pem
