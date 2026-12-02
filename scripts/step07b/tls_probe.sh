#!/usr/bin/env bash
# Run in a dedicated guest. All TLS traffic stays on its loopback.
set -euo pipefail
umask 077
openssl=$(realpath "${1:?dedicated OpenSSL binary required}")
work=$(mktemp -d)
server=
cleanup() {
    if [[ -n $server ]]; then
        kill "$server" 2>/dev/null || true
        wait "$server" 2>/dev/null || true
    fi
    rm -rf -- "$work"
}
trap cleanup EXIT
cd "$work"
"$openssl" req -new -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 \
    -keyout private.pem -out cert.pem -noenc -subj /CN=localhost -sha256 -days 1
policy=(-tls1_3 -ciphersuites TLS_AES_128_GCM_SHA256 -groups P-256 -sigalgs ecdsa_secp256r1_sha256)
"$openssl" s_server -accept 127.0.0.1:44330 "${policy[@]}" -cert cert.pem -key private.pem \
    -www -naccept 1 > server.log 2>&1 &
server=$!
for attempt in {1..40}; do
    if grep -q '^ACCEPT' server.log; then break; fi
    kill -0 "$server"
    sleep 0.1
done
if ! printf 'GET / HTTP/1.0\r\n\r\n' | timeout 15 "$openssl" s_client \
        -connect 127.0.0.1:44330 "${policy[@]}" -CAfile cert.pem \
        -verify_hostname localhost -verify_return_error -ign_eof -brief > client.log 2>&1; then
    cat client.log server.log >&2
    exit 1
fi
wait "$server"
server=
grep -E '^(Protocol version|Ciphersuite|Verification|Peer signature type|Negotiated TLS1.3 group):' client.log
grep -q 'Protocol version: TLSv1.3' client.log
grep -q 'Ciphersuite: TLS_AES_128_GCM_SHA256' client.log
grep -q 'Verification: OK' client.log
