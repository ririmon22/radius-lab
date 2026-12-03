#!/usr/bin/env bash
# Run inside one of the existing isolated supplicant guests.
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only fixture required}")
work=$(realpath -m "${2:?new private directory required}")
source=$(realpath "${3:?verified wpa_supplicant 2.12 source tree required}")
expected=${4:?accept or reject required}
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
(cd "$media" && sha256sum --strict -c SOURCES.sha256 >/dev/null)
mkdir -m 700 "$work"
cc -D_DEFAULT_SOURCE -DCONFIG_CTRL_IFACE -DCONFIG_CTRL_IFACE_UNIX \
    -I "$source/src" -I "$source/src/utils" -I "$source/src/common" \
    "$media/eap_control_probe.c" "$source/src/common/wpa_ctrl.c" "$source/src/utils/os_unix.c" \
    -o "$work/probe"
export OPENSSL_CONF="$media/openssl-policy.cnf"
cat > "$work/peer.conf" <<CONFIG
ap_scan=0
ctrl_interface=$work/control
network={
 key_mgmt=IEEE8021X
 eap=TLS
 identity="anonymous@level0.test"
 ca_cert="$media/ca.pem"
 client_cert="$media/client.pem"
 private_key="$media/client.key"
 domain_match="radius.level0.test"
 phase1="tls_disable_tlsv1_0=1 tls_disable_tlsv1_1=1 tls_disable_tlsv1_2=1 tls_disable_tlsv1_3=0"
 ocsp=2
 eapol_flags=0
 disabled=1
}
CONFIG
"$source/wpa_supplicant/wpa_supplicant" -D wired -i access0 -c "$work/peer.conf" > "$work/peer.log" 2>&1 &
child=$!
trap 'kill "$child" 2>/dev/null || true; wait "$child" 2>/dev/null || true' EXIT
for attempt in {1..80}; do
    kill -0 "$child"
    if [[ -S $work/control/access0 ]]; then break; fi
    sleep 0.05
done
"$work/probe" "$work/control/access0" "$expected"
