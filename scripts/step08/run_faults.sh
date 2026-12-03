#!/usr/bin/env bash
# Run inside the isolated RADIUS VM with its STEP 07-C loopback fixture.
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only role fixture required}")
prefix=$(realpath "${2:?FreeRADIUS prefix required}")
previous=$(realpath "${3:?STEP 07-C loopback evidence directory required}")
peer=$(realpath "${4:?eapol_test path required}")
ssl=$(realpath "${5:?dedicated OpenSSL prefix required}")
work=$(realpath -m "${6:?new private evidence directory required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
(cd "$media" && sha256sum --strict -c SOURCES.sha256 >/dev/null)
mkdir -m 700 "$work"
ns="rlab-step08-$$"
daemon=
stop() {
    if [[ -n $daemon ]]; then
        kill "$daemon" 2>/dev/null || true
        wait "$daemon" 2>/dev/null || true
        daemon=
    fi
}
cleanup() {
    stop
    ip netns del "$ns" 2>/dev/null || true
}
trap cleanup EXIT
ip netns add "$ns"
ip -n "$ns" link set lo up
enter=(ip netns exec "$ns" env "LD_LIBRARY_PATH=$ssl/lib:$prefix/lib")
profile="$media/openssl-policy.cnf"
secret=$(cat "$media/radius.secret")

run_case() {
    local id=$1 leaf=$2 status=$3 trust=$4 client=$5 protocol=$6 outcome=$7
    local config="$work/$id" evidence rc=0
    cp -a "$previous/raddb" "$config" || exit 1
    sed -i -e "s|private_key_file = .*|private_key_file = $media/$leaf.key|" \
        -e "s|certificate_file = .*|certificate_file = $media/$leaf.pem|" \
        -e "s|ca_file = .*|ca_file = $media/$trust|" \
        -e "s|ocsp_staple_file = .*|ocsp_staple_file = $media/$status|" "$config/mods-enabled/eap" || exit 1
    sed -i "s|$previous/decisions.jsonl|$config/decisions.jsonl|" "$config/mods-enabled/decisions" || exit 1
    "${enter[@]}" OPENSSL_CONF="$profile" "$prefix/sbin/radiusd" -C -l stdout -d "$config" \
        > "$config/check.log" 2>&1 || exit 1
    "${enter[@]}" OPENSSL_CONF="$profile" "$prefix/sbin/radiusd" -f -l stdout -d "$config" \
        > "$config/server.log" 2>&1 &
    daemon=$!
    for attempt in {1..40}; do
        kill -0 "$daemon" || exit 1
        if ip netns exec "$ns" ss -Hlun | grep -q ':18120[[:space:]]'; then break; fi
        sleep 0.1
    done
    ip netns exec "$ns" ss -Hlun | grep -q ':18120[[:space:]]' || exit 1

    local peer_profile=$profile tls12=1 tls13=0
    if [[ $protocol == tls12-only ]]; then
        peer_profile=/dev/null
        tls12=0
        tls13=1
    fi
    cat > "$config/peer.conf" <<CONFIG
ap_scan=0
network={
 key_mgmt=IEEE8021X
 eap=TLS
 identity="anonymous@level0.test"
 ca_cert="$media/ca.pem"
 client_cert="$media/$client.pem"
 private_key="$media/$client.key"
 domain_match="radius.level0.test"
 phase1="tls_disable_tlsv1_0=1 tls_disable_tlsv1_1=1 tls_disable_tlsv1_2=$tls12 tls_disable_tlsv1_3=$tls13"
 ocsp=2
 eapol_flags=0
}
CONFIG
    evidence=$("${enter[@]}" OPENSSL_CONF="$peer_profile" "$peer" -c "$config/peer.conf" \
        -a 127.0.0.1 -p 18120 -s "$secret" -e -t 10 2>&1 |
        awk '/^RADIUS message: code=[23] / || /^MPPE keys OK: / ||
             /CTRL-EVENT-EAP-(SUCCESS|FAILURE|TLS-CERT-ERROR)/ ||
             /ACKing protected success|alert.*(protocol version|unknown ca)|certificate has expired/ ||
             /^   Attribute 102 \(EAP-Key-Name\) length=67$/') || rc=$?
    printf '%s rc=%s\n%s\n' "$id" "$rc" "$evidence"
    grep -E 'Configured server OCSP staple is unavailable or invalid|unable to get (issuer certificate|certificate CRL)|CRL has expired|unsupported protocol|certificate verify failed' \
        "$config/server.log" || true
    stop
    if [[ $outcome == accept ]]; then
        [[ $rc == 0 && $evidence == *'code=2 (Access-Accept)'* &&
           $evidence == *'MPPE keys OK: 1  mismatch: 0'* &&
           $evidence == *'(EAP-Key-Name) length=67'* ]]
    else
        [[ $rc != 0 && $evidence == *'code=3 (Access-Reject)'* &&
           $evidence != *'ACKing protected success'* &&
           $evidence != *'code=2 (Access-Accept)'* ]]
    fi
}

failures=0
for spec in \
    'control server valid.ocsp trust-crl.pem valid tls13 accept' \
    'untrusted-client server valid.ocsp trust-crl.pem untrusted tls13 reject' \
    'expired-server expired-server expired-server.ocsp trust-crl.pem valid tls13 reject' \
    'revoked-server server revoked-server.ocsp trust-crl.pem valid tls13 reject' \
    'missing-crl server valid.ocsp ca.pem valid tls13 reject' \
    'expired-crl server valid.ocsp expired-trust-crl.pem valid tls13 reject' \
    'tls12-only server valid.ocsp trust-crl.pem valid tls12-only reject'; do
    read -ra args <<< "$spec"
    if run_case "${args[@]}"; then
        printf '%s result=expected\n' "${args[0]}"
    else
        printf '%s result=unexpected\n' "${args[0]}"
        failures=$((failures + 1))
    fi
done
test "$failures" -eq 0
