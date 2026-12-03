#!/usr/bin/env bash
# Run with the lab guest's namespace privileges. Uses only synthetic credentials.
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only fixture directory required}")
prefix=$(realpath "${2:?FreeRADIUS installation prefix required}")
peer=$(realpath "${3:?eapol_test path required}")
ssl=$(realpath "${4:?dedicated OpenSSL prefix required}")
work=$(realpath -m "${5:?new private evidence directory required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
(cd "$media" && sha256sum --strict -c SOURCES.sha256 >/dev/null)
mkdir -m 700 "$work"
ns="rlab-fr3-$$"
daemon=
nas=
supplicant=
stop() {
    if [[ -n $daemon ]]; then
        kill "$daemon" 2>/dev/null || true
        wait "$daemon" 2>/dev/null || true
        daemon=
    fi
}
cleanup() {
    for pid in "$supplicant" "$nas"; do
        if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
    done
    stop
    ip netns del "$ns" 2>/dev/null || true
}
trap cleanup EXIT
ip netns add "$ns"
ip -n "$ns" link set lo up
enter=(ip netns exec "$ns" env "OPENSSL_CONF=$media/openssl-policy.cnf"
       "LD_LIBRARY_PATH=$ssl/lib:$prefix/lib")
secret=$(cat "$media/radius.secret")
cp -a "$prefix/etc/raddb" "$work/raddb"
cd "$work/raddb"
# Leave the installed tree intact and disable inherited module/site links.
mv mods-enabled mods-unused
mv sites-enabled sites-unused
mkdir mods-enabled sites-enabled
cat > clients.conf <<CONFIG
client probe {
 ipaddr = 127.0.0.1
 secret = $secret
 require_message_authenticator = yes
}
CONFIG
cat > mods-enabled/eap <<CONFIG
eap {
 default_eap_type = tls
 tls-config lab {
  private_key_file = $media/server.key
  certificate_file = $media/server.pem
  ca_file = $media/trust-crl.pem
  check_crl = yes
  check_all_crl = yes
  ocsp_staple_file = $work/current.ocsp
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
}
CONFIG
cat > mods-enabled/decisions <<CONFIG
linelog registered {
 filename = $work/decisions.jsonl
 format = '{"certificate":"valid","registration":"accepted"}'
}
linelog accepted_profile {
 filename = $work/decisions.jsonl
 format = '{"result":"accepted","version":"%{session-state:TLS-Session-Version}","cipher":"%{session-state:TLS-Session-Cipher-Suite}","emsk_internal":true}'
}
linelog unregistered {
 filename = $work/decisions.jsonl
 format = '{"certificate":"valid","registration":"rejected"}'
}
CONFIG
cat > sites-enabled/probe <<'CONFIG'
server probe {
 listen {
  ipaddr = 127.0.0.1
  port = 18120
  type = auth
 }
 authorize {
  eap
 }
 authenticate {
  eap
 }
 post-auth {
  if (&request:EAP-Key-Name && &reply:EAP-Session-Id) {
   update reply {
    &EAP-Key-Name := &reply:EAP-Session-Id
   }
  }
  if (&reply:EAP-EMSK) {
   accepted_profile
   update reply {
    &EAP-EMSK !* ANY
   }
  }
 }
}
server check-peer {
 authorize {
  if (&TLS-Client-Cert-Common-Name == "supplicant-a") {
   registered
   update control {
    &Auth-Type := Accept
   }
  }
  else {
   unregistered
   update control {
    &Auth-Type := Reject
   }
  }
 }
}
CONFIG
ln -s "$media/valid.ocsp" "$work/current.ocsp"
"${enter[@]}" "$prefix/sbin/radiusd" -C -l stdout -d "$PWD" > "$work/config-check.log" 2>&1
"${enter[@]}" "$prefix/sbin/radiusd" -f -l stdout -d "$PWD" > "$work/server.log" 2>&1 &
daemon=$!
for attempt in {1..40}; do
    kill -0 "$daemon"
    if ip netns exec "$ns" ss -Hlun | grep -q ':18120[[:space:]]'; then break; fi
    sleep 0.1
done
ip netns exec "$ns" ss -Hlun | grep -q ':18120[[:space:]]'

probe() {
    local case_id=$1 credential=$2 expected=$3 domain=${4:-radius.level0.test}
    local result=0 evidence
    cat > "$work/$case_id.conf" <<CONFIG
ap_scan=0
network={
 key_mgmt=IEEE8021X
 eap=TLS
 identity="anonymous@level0.test"
 ca_cert="$media/ca.pem"
 client_cert="$media/$credential.pem"
 private_key="$media/$credential.key"
 domain_match="$domain"
 phase1="tls_disable_tlsv1_0=1 tls_disable_tlsv1_1=1 tls_disable_tlsv1_2=1 tls_disable_tlsv1_3=0"
 ocsp=2
 eapol_flags=0
}
CONFIG
    evidence=$("${enter[@]}" "$peer" -c "$work/$case_id.conf" -a 127.0.0.1 -p 18120 -s "$secret" -e -t 12 2>&1 |
        awk '/^ +Attribute [0-9]+ \(EAP-EMSK\) / { print "UNEXPECTED EMSK ATTRIBUTE"; next }
             /^(SUCCESS|FAILURE|MPPE keys OK: [0-9]+  mismatch: [0-9]+)$/ ||
             /^RADIUS message: code=[23] / ||
             /^ +Attribute [0-9]+ \(EAP-Key-Name\) length=[0-9]+$/ ||
             /EAP-TLS: ACKing protected success indication/ ||
             /CTRL-EVENT-EAP-(SUCCESS|FAILURE|TLS-CERT-ERROR)/ ||
             /TLS:.*([Oo][Cc][Ss][Pp]|[Cc]ipher|TLSv1.3)/') || result=$?
    printf '%s rc=%s\n%s\n' "$case_id" "$result" "$evidence"
    if [[ $expected == accept ]]; then
        [[ $result == 0 && $evidence == *'code=2 (Access-Accept)'* &&
           $evidence == *'MPPE keys OK: 1  mismatch: 0'* &&
           $evidence == *'ACKing protected success indication'* &&
           $evidence == *'(EAP-Key-Name) length=67'* &&
           $evidence != *'UNEXPECTED EMSK ATTRIBUTE'* ]]
    else
        [[ $result != 0 && $evidence == *'code=3 (Access-Reject)'* &&
           $evidence == *FAILURE* && $evidence != *'code=2 (Access-Accept)'* &&
           $evidence != *'ACKing protected success indication'* &&
           $evidence != *'UNEXPECTED EMSK ATTRIBUTE'* ]]
    fi
}
probe_wired() {
    local hostapd client_dir state
    hostapd=$(realpath "$1")
    client_dir=${peer%/*}
    ip -n "$ns" link add nas0 type veth peer name peer0
    ip -n "$ns" link set nas0 up
    ip -n "$ns" link set peer0 up
    printf '%s\n' 'interface=nas0' 'driver=wired' 'ieee8021x=1' 'eap_server=0' \
        'own_ip_addr=127.0.0.1' 'auth_server_addr=127.0.0.1' 'auth_server_port=18120' \
        "auth_server_shared_secret=$secret" > "$work/nas.conf"
    printf 'ctrl_interface=%s/control\n' "$work" > "$work/wired.conf"
    sed '/^network={/a\ disabled=1' "$work/positive.conf" >> "$work/wired.conf"
    "${enter[@]}" "$hostapd" "$work/nas.conf" > "$work/nas.log" 2>&1 &
    nas=$!
    "${enter[@]}" "$client_dir/wpa_supplicant" -D wired -i peer0 -c "$work/wired.conf" \
        > "$work/wired.log" 2>&1 &
    supplicant=$!
    local cli=("$client_dir/wpa_cli" -p "$work/control" -i peer0)
    for attempt in {1..50}; do
        kill -0 "$nas" "$supplicant"
        if [[ -S $work/control/peer0 ]]; then break; fi
        sleep 0.1
    done
    state=$("${cli[@]}" status)
    ! grep -qx 'EAP state=SUCCESS' <<< "$state" || return 1
    "${cli[@]}" enable_network 0 | grep -qx OK
    for attempt in {1..60}; do
        state=$("${cli[@]}" status)
        if grep -qx 'EAP state=SUCCESS' <<< "$state"; then
            printf '%s\n' 'wired-hostapd: success after ENABLE_NETWORK'
            grep -E '^(EAP state|eap_tls_version|EAP TLS cipher|tls_session_reused)=' <<< "$state"
            grep -qx 'eap_tls_version=TLSv1.3' <<< "$state" &&
                grep -qx 'EAP TLS cipher=TLS_AES_128_GCM_SHA256' <<< "$state" &&
                grep -qx 'tls_session_reused=0' <<< "$state"
            return
        fi
        sleep 0.2
    done
    grep -E 'CTRL-EVENT-EAP-' "$work/wired.log" | tail -12 >&2
    return 1
}
replace_staple() {
    ln -s "$media/$1" "$work/next.ocsp"
    mv -T "$work/next.ocsp" "$work/current.ocsp"
}
probe positive valid accept
probe revoked revoked reject
probe expired expired reject
probe unregistered unregistered reject
probe wrong-server-name valid reject mismatch.level0.test
replace_staple absent.ocsp
probe missing-staple valid reject
replace_staple wrong-target.ocsp
probe wrong-target-staple valid reject
replace_staple bad-signature.ocsp
probe bad-signature-staple valid reject
replace_staple no-next-update.ocsp
probe no-next-update-staple valid reject
if "$ssl/bin/openssl" ocsp -respin "$media/short-lived.ocsp" -issuer "$media/ca.pem" \
    -cert "$media/server.pem" -CAfile "$media/ca.pem" -no_nonce -validity_period 0 2>&1 | grep -q 'status expired'; then
    replace_staple short-lived.ocsp
    probe expired-staple valid reject
else
    printf 'expired-staple INVALID FIXTURE (expected a verified but expired response)\n' >&2
    exit 1
fi
replace_staple valid.ocsp
probe restored valid accept
if [[ $# -ge 6 ]]; then probe_wired "$6"; fi
grep -Fx '{"certificate":"valid","registration":"accepted"}' "$work/decisions.jsonl"
grep -Fx '{"certificate":"valid","registration":"rejected"}' "$work/decisions.jsonl"
grep -Fx '{"result":"accepted","version":"TLS 1.3","cipher":"TLS_AES_128_GCM_SHA256","emsk_internal":true}' "$work/decisions.jsonl"
