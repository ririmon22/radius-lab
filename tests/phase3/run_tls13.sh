#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
trap 'rm -f -- "$work"/{tls13,evidence,ca.key,ca.pem,ca.srl,leaf.key,leaf.csr,leaf.pem,generations,peer-a,peer-b}; rmdir -- "$work"' EXIT
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -noenc -days 1 \
    -subj /CN=teap-fixture-ca -keyout "$work/ca.key" -out "$work/ca.pem" 2>/dev/null
openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:P-256 -noenc \
    -subj /CN=teap-fixture -keyout "$work/leaf.key" -out "$work/leaf.csr" 2>/dev/null
openssl x509 -req -in "$work/leaf.csr" -CA "$work/ca.pem" -CAkey "$work/ca.key" \
    -CAcreateserial -days 1 -out "$work/leaf.pem" 2>/dev/null
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror $(pkg-config --cflags openssl) -Isrc/teap -Isrc/attestation \
    src/teap/tls13.c src/attestation/evidence.c src/attestation/exchange.c \
    src/attestation/teap_policy.c src/attestation/registry.c src/attestation/pair.c src/attestation/cak.c \
    src/attestation/{generation,rendezvous,cak_wire,cak_peer,cak_frame,pair_worker,pair_exchange,cak_ipc}.c tests/phase3/tls13.c $(pkg-config --libs openssl) -pthread -o "$work/tls13"
printf '0\n' > "$work/generations"
printf '0\n' > "$work/peer-a"
printf '0\n' > "$work/peer-b"
actual=$("$work/tls13" "$work/leaf.pem" "$work/leaf.key" "$work/ca.pem" "$work/generations" "$work/peer-a" "$work/peer-b")
expected=$(python3 -c 'import hmac; print(hmac.new(bytes(range(20)), bytes(range(40))+bytes(40)+bytes((0x37,1,2,3)), "sha256").digest()[:20].hex())')
test "$actual" = "$expected"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror $(pkg-config --cflags openssl) -Isrc/attestation \
    src/attestation/evidence.c src/attestation/exchange.c src/attestation/pair.c src/attestation/cak.c tests/phase3/evidence_pair.c $(pkg-config --libs openssl) -o "$work/evidence"
"$work/evidence"
printf '%s\n' 'TLS 1.3 mutual TLS, TEAP derivation, independent MAC and mismatch rejection: pass'
printf '%s\n' 'TLS 1.3 mock Evidence exchange, accepted and rejected measurement: pass'
printf '%s\n' 'Dual TLS CAK delivery, partial receipt expiry and durable generation floor: pass'
printf '%s\n' 'CAK IPC peer credentials, session binding, deadline and generation floor: pass'
