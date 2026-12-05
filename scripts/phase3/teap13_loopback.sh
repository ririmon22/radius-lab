#!/usr/bin/env bash
# Run inside a dedicated guest or an isolated network namespace.
set -euo pipefail
umask 077
media=$(realpath "${1:?private synthetic STEP 07-C fixture directory required}")
prefix=$(realpath "${2:?TEAP FreeRADIUS installation prefix required}")
peer=$(realpath "${3:?TEAP eapol_test binary required}")
work=$(realpath -m "${4:?new private trial directory required}")
expected=${5:-accept}
case "$expected" in accept|binding-reject|evidence-reject|phase5-unreceived) ;; *) exit 2 ;; esac
export OPENSSL_CONF="$media/openssl-policy.cnf"
mkdir -m 700 "$work"
cp -a "$prefix/etc/raddb" "$work/raddb"
cd "$work/raddb"
mv mods-enabled mods-unused
mv sites-enabled sites-unused
mkdir mods-enabled sites-enabled
secret=$(cat "$media/radius.secret")
cat > clients.conf <<CONFIG
client probe {
 ipaddr = 127.0.0.1
 secret = $secret
 require_message_authenticator = yes
}
CONFIG
cat > mods-enabled/eap <<CONFIG
eap {
 default_eap_type = teap
 tls-config lab {
  private_key_file = $media/server.key
  certificate_file = $media/server.pem
  ca_file = $media/trust-crl.pem
  check_crl = yes
  check_all_crl = yes
  ocsp_staple_file = $media/valid.ocsp
  tls_min_version = "1.3"
  tls_max_version = "1.3"
  cipher_suites = "TLS_AES_128_GCM_SHA256"
  group_list = "P-256"
  sigalgs_list = "ecdsa_secp256r1_sha256"
  cache {
   enable = no
  }
 }
 tls {
  tls = lab
  virtual_server = check-peer
  authorize_before_success = yes
 }
 teap {
  tls = lab
  default_eap_type = tls
  require_client_cert = yes
  authority_identity = "radius.level0.test"
  virtual_server = teap-inner
 }
}
CONFIG
cat > sites-enabled/teap <<'CONFIG'
server teap-probe {
 listen {
  ipaddr = 127.0.0.1
  port = 18130
  type = auth
 }
 authorize {
  eap
 }
 authenticate {
  eap
 }
}
server teap-inner {
 authorize {
  eap
 }
 authenticate {
  eap
 }
}
server check-peer {
 authorize {
  if (&TLS-Client-Cert-Common-Name == "supplicant-a" || &TLS-Client-Cert-Common-Name == "supplicant-b") {
   update control {
    &Auth-Type := Accept
   }
  }
  else {
   update control {
    &Auth-Type := Reject
   }
  }
 }
}
CONFIG
cat > "$work/peer.conf" <<CONFIG
ap_scan=0
network={
 key_mgmt=IEEE8021X
 eap=TEAP
 identity="anonymous@level0.test"
 ca_cert="$media/ca.pem"
 client_cert="$media/valid.pem"
 private_key="$media/valid.key"
 domain_match="radius.level0.test"
 ca_cert2="$media/ca.pem"
 client_cert2="$media/valid.pem"
 private_key2="$media/valid.key"
 domain_match2="radius.level0.test"
 phase1="tls_disable_tlsv1_0=1 tls_disable_tlsv1_1=1 tls_disable_tlsv1_2=1 tls_disable_tlsv1_3=0"
 phase2="auth=TLS tls_disable_tlsv1_0=1 tls_disable_tlsv1_1=1 tls_disable_tlsv1_2=1 tls_disable_tlsv1_3=0"
 ocsp=2
 ocsp2=2
 eapol_flags=0
}
CONFIG
"$prefix/sbin/radiusd" -C -l stdout -d "$PWD" > "$work/config-check.log" 2>&1
if [[ ${RLAB_TEAP_CONFIG_CHECK_ONLY:-0} == 1 ]]; then exit 0; fi
"$prefix/sbin/radiusd" -f -l stdout -d "$PWD" > "$work/server.log" 2>&1 &
daemon=$!
trap 'kill "$daemon" 2>/dev/null || true; wait "$daemon" 2>/dev/null || true' EXIT
for attempt in {1..40}; do
    kill -0 "$daemon"
    if grep -qs 'Ready to process requests' "$work/server.log"; then break; fi
    sleep 0.1
done
grep -q 'Ready to process requests' "$work/server.log"
if [[ -n ${RLAB_TEAP_PHASE5_JOURNAL:-} ]]; then
    # Use separate endpoint credentials and separately provisioned generation files.
    test -r "$media/peer-b.registry"
    sed 's|/valid.pem|/valid-b.pem|g; s|/valid.key|/valid-b.key|g' "$work/peer.conf" > "$work/peer-b.conf"
    run_endpoint() {
        local side=$1 config=$2 registry=$3 mac=$4
        env RLAB_TEAP_EVIDENCE_PEER="$media/$registry" \
            RLAB_TEAP_PHASE5_PEER_JOURNAL="$work/generation-$side" \
            "$peer" -c "$config" -a 127.0.0.1 -p 18130 -s "$secret" -M "$mac" -t 25 2>&1 |
            awk '/^(SUCCESS|FAILURE|MPPE keys OK: [0-9]+  mismatch: [0-9]+)$/ ||
                 /^RADIUS message: code=[23] \(Access-(Accept|Reject)\)/ ||
                 /CTRL-EVENT-EAP-(SUCCESS|FAILURE)/ {print}' > "$work/peer-$side-summary.log"
    }
    printf '0\n' > "$work/generation-a"
    printf '0\n' > "$work/generation-b"
    if [[ $expected == phase5-unreceived ]]; then
        printf '18446744073709551615\n' >> "$work/generation-b"
    fi
    run_endpoint a "$work/peer.conf" peer.registry 02:00:00:00:05:01 &
    child_a=$!
    run_endpoint b "$work/peer-b.conf" peer-b.registry 02:00:00:00:05:02 &
    child_b=$!
    status=0
    wait "$child_a" || status=1
    wait "$child_b" || status=1
    for side in a b; do cat "$work/peer-$side-summary.log"; done
    if [[ $expected == phase5-unreceived ]]; then
        test "$status" -ne 0
        ! grep -Eq '^SUCCESS$|^RADIUS message: code=2|CTRL-EVENT-EAP-SUCCESS' "$work"/peer-*-summary.log
        grep -q '^RADIUS message: code=3 (Access-Reject)' "$work/peer-b-summary.log"
        exit 0
    fi
    for side in a b; do
        grep -qx SUCCESS "$work/peer-$side-summary.log" || status=1
        grep -qx 'MPPE keys OK: 1  mismatch: 0' "$work/peer-$side-summary.log" || status=1
        grep -q '^RADIUS message: code=2 (Access-Accept)' "$work/peer-$side-summary.log" || status=1
        test "$(tail -1 "$work/generation-$side")" != 0 || status=1
    done
    exit "$status"
fi
# Persist only an allowlist of outcome lines. eapol_test debug can display protocol attributes.
set +e
"$peer" -c "$work/peer.conf" -a 127.0.0.1 -p 18130 -s "$secret" -t 12 2>&1 |
    awk '/^(SUCCESS|FAILURE|MPPE keys OK: [0-9]+  mismatch: [0-9]+)$/ ||
         /CTRL-EVENT-EAP-(SUCCESS|FAILURE|METHOD|TLS-CERT-ERROR)/ ||
         /^RADIUS message: code=[23] \(Access-(Accept|Reject)\)/ ||
         /TLSv1\.3|Compound MAC did not match|Authentication completed successfully|Protected Result verified|RLAB test: corrupted Compound MAC/ {print}' |
    tee "$work/peer-summary.log"
trial_status=("${PIPESTATUS[@]}")
set -e
test "${trial_status[1]}" -eq 0
test "${trial_status[2]}" -eq 0
case "$expected" in
    accept)
        test "${trial_status[0]}" -eq 0
        grep -qx 'SUCCESS' "$work/peer-summary.log"
        grep -qx 'MPPE keys OK: 1  mismatch: 0' "$work/peer-summary.log"
        grep -q '^RADIUS message: code=2 (Access-Accept)' "$work/peer-summary.log"
        ;;
    evidence-reject)
        test "${trial_status[0]}" -ne 0
        grep -q 'Phase 4: Evidence rejected' "$work/server.log"
        grep -q '^RADIUS message: code=3 (Access-Reject)' "$work/peer-summary.log"
        grep -qx 'FAILURE' "$work/peer-summary.log"
        if grep -Eq '^SUCCESS$|^RADIUS message: code=2|CTRL-EVENT-EAP-SUCCESS' "$work/peer-summary.log"; then
            exit 1
        fi
        ;;
    binding-reject)
        test "${trial_status[0]}" -ne 0
        grep -q 'RLAB test: corrupted Compound MAC' "$work/peer-summary.log"
        grep -q '^RADIUS message: code=3 (Access-Reject)' "$work/peer-summary.log"
        grep -qx 'FAILURE' "$work/peer-summary.log"
        if grep -Eq '^SUCCESS$|^RADIUS message: code=2|CTRL-EVENT-EAP-SUCCESS' "$work/peer-summary.log"; then
            exit 1
        fi
        ;;
esac
