#!/usr/bin/env bash
# Isolated backend comparison. Use role-local synthetic fixtures only.
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only fixture media required}")
binaries=$(realpath "${2:?hostap build directory required}")
work=$(mktemp -d /var/tmp/rlab07c.XXXXXXXX)
ns=${work##*/}
daemon=
nas=
supplicant=
cleanup() {
    for pid in "$supplicant" "$nas" "$daemon"; do
        if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
    done
    ip netns del "$ns" 2>/dev/null || true
    rm -rf -- "$work"
}
trap cleanup EXIT
(cd "$media" && sha256sum --strict -c SOURCES.sha256 >/dev/null)
ip netns add "$ns"
ip -n "$ns" link set lo up
ip -n "$ns" link add backend0 type veth peer name unused0
ip -n "$ns" link set backend0 up
ip -n "$ns" link set unused0 up
enter=(ip netns exec "$ns" env "OPENSSL_CONF=$media/openssl-policy.cnf")
secret=$(cat "$media/radius.secret")
printf '127.0.0.1 %s\n' "$secret" > "$work/clients"
printf '"supplicant-a@level0.test" TLS\n' > "$work/users"
backend="$binaries/hostapd-2.12.1/hostapd/hostapd"
peer="$binaries/wpa_supplicant-2.12/wpa_supplicant/eapol_test"
printf '%s\n' 'interface=backend0' 'driver=wired' 'ieee8021x=1' 'eap_server=1' \
    'tls_flags=[DISABLE-TLSv1.0][DISABLE-TLSv1.1][DISABLE-TLSv1.2][ENABLE-TLSv1.3]' \
    'tls_session_lifetime=0' 'check_crl=2' 'check_crl_strict=1' 'check_cert_subject=CN=supplicant-a' \
    "eap_user_file=$work/users" "radius_server_clients=$work/clients" \
    'radius_server_auth_port=18120' 'radius_server_acct_port=0' \
    "ca_cert=$media/trust-crl.pem" "server_cert=$media/server.pem" \
    "private_key=$media/server.key" > "$work/base.conf"
start_backend() {
    local status=$1
    cp "$work/base.conf" "$work/hostapd.conf"
    if [[ -n $status ]]; then printf 'ocsp_stapling_response=%s/%s\n' "$media" "$status" >> "$work/hostapd.conf"; fi
    "${enter[@]}" "$backend" "$work/hostapd.conf" > "$work/server.log" 2>&1 &
    daemon=$!
    for attempt in {1..40}; do
        if ! kill -0 "$daemon"; then sed -n '1,20p' "$work/server.log" >&2; return 1; fi
        if ip netns exec "$ns" ss -Hlun | grep -q ':18120[[:space:]]'; then return; fi
        sleep 0.1
    done
    return 1
}
peer_config() {
    local credential=$1 disabled=${2:-0}
    local domain=${3:-radius.level0.test}
    cat > "$work/peer.conf" <<CONFIG
ap_scan=0
ctrl_interface=$work/control
network={
 key_mgmt=IEEE8021X
 eap=TLS
 identity="supplicant-a@level0.test"
 ca_cert="$media/ca.pem"
 client_cert="$media/$credential.pem"
 private_key="$media/$credential.key"
 domain_match="$domain"
 phase1="tls_disable_tlsv1_0=1 tls_disable_tlsv1_1=1 tls_disable_tlsv1_2=1 tls_disable_tlsv1_3=0"
 ocsp=2
 eapol_flags=0
 disabled=$disabled
}
CONFIG
}
probe() {
    local name=$1 credential=$2 expected=$3 result=0
    peer_config "$credential" 0 "${4:-radius.level0.test}"
    # Filter the peer stream before storing output. Never retain TLS/MPPE key dumps.
    local evidence
    set +e
    evidence=$("${enter[@]}" "$peer" -c "$work/peer.conf" -a 127.0.0.1 -p 18120 -s "$secret" -e -t 12 2>&1 |
        awk '/^(SUCCESS|FAILURE|MPPE keys OK: [0-9]+  mismatch: [0-9]+)$/ ||
             /^RADIUS message: code=[23] / ||
             /^ +Attribute [0-9]+ \(EAP-Key-Name\) length=[0-9]+$/ ||
             /EAP-TLS: ACKing protected success indication/ ||
             /CTRL-EVENT-EAP-(SUCCESS|FAILURE|TLS-CERT-ERROR)/ ||
             /TLS:.*([Oo][Cc][Ss][Pp]|[Cc]ipher|TLSv1.3)/')
    result=$?
    set -e
    printf '%s rc=%s\n%s\n' "$name" "$result" "$evidence"
    if [[ $expected == accept ]]; then
        [[ $result == 0 && $evidence == *'code=2 (Access-Accept)'* &&
           $evidence == *'MPPE keys OK: 1  mismatch: 0'* &&
           $evidence == *'ACKing protected success indication'* ]]
    else
        [[ $result != 0 && $evidence == *'code=3 (Access-Reject)'* && $evidence == *FAILURE* ]]
    fi
}
probe_wired_nas() {
    local client_dir=${peer%/*}
    local state=
    ip -n "$ns" link add nas0 type veth peer name peer0
    ip -n "$ns" link set nas0 up
    ip -n "$ns" link set peer0 up
    printf '%s\n' 'interface=nas0' 'driver=wired' 'ieee8021x=1' 'eap_server=0' \
        'own_ip_addr=127.0.0.1' 'auth_server_addr=127.0.0.1' 'auth_server_port=18120' \
        "auth_server_shared_secret=$secret" > "$work/nas.conf"
    "${enter[@]}" "$backend" "$work/nas.conf" > "$work/nas.log" 2>&1 &
    nas=$!
    peer_config valid 1
    "${enter[@]}" "$client_dir/wpa_supplicant" -D wired -i peer0 -c "$work/peer.conf" -d \
        > "$work/wired.log" 2>&1 &
    supplicant=$!
    for attempt in {1..50}; do
        if [[ -S $work/control/peer0 ]]; then break; fi
        kill -0 "$nas" "$supplicant"
        sleep 0.1
    done
    local cli=("$client_dir/wpa_cli" -p "$work/control" -i peer0)
    state=$("${cli[@]}" status)
    if grep -q '^EAP state=SUCCESS$' <<< "$state"; then return 1; fi
    "${cli[@]}" enable_network 0 | grep -qx OK
    for attempt in {1..60}; do
        state=$("${cli[@]}" status)
        if grep -q '^EAP state=SUCCESS$' <<< "$state"; then
            grep -E '^(wpa_state|EAP state|eap_tls_version|EAP TLS cipher|tls_session_reused)=' <<< "$state"
            grep -qx 'eap_tls_version=TLSv1.3' <<< "$state"
            grep -qx 'EAP TLS cipher=TLS_AES_128_GCM_SHA256' <<< "$state"
            grep -qx 'tls_session_reused=0' <<< "$state"
            grep -E 'ACKing protected success indication|CTRL-EVENT-EAP-SUCCESS' "$work/wired.log"
            return
        fi
        sleep 0.2
    done
    grep -E 'CTRL-EVENT-EAP-|(^| )RADIUS.*(Access|fail|Reject)|Failed to' "$work/wired.log" | tail -15 >&2
    return 1
}
start_backend valid.ocsp
probe positive valid accept
probe revoked revoked reject
probe expired expired reject
probe unregistered unregistered reject
probe wrong-server-name valid reject mismatch.level0.test
if [[ ${RUN_WIRED:-0} == 1 ]]; then
    probe_wired_nas
    kill "$supplicant" "$nas"
    wait "$supplicant" "$nas" || true
    supplicant=
    nas=
fi
kill "$daemon"
wait "$daemon" || true
daemon=
start_backend ''
probe missing-staple valid reject
kill "$daemon"
wait "$daemon" || true
daemon=
start_backend short-lived.ocsp
probe expired-staple valid reject
kill "$daemon"
wait "$daemon" || true
daemon=
start_backend wrong-target.ocsp
probe wrong-target-staple valid reject
