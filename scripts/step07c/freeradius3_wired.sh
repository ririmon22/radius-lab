#!/usr/bin/env bash
# Run one role of the inter-VM proof on the existing isolated guest.
# Switch and RADIUS remain in the foreground with a bounded lifetime.
set -euo pipefail
umask 077
role=${1:?radius, switch, or peer required}
media=$(realpath "${2:?read-only role fixture required}")
work=$(realpath -m "${3:?new private work directory required}")
binary=$(realpath "${4:?role binary required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
mkdir -m 700 "$work"
if [[ -e $media/SOURCES.sha256 ]]; then
    (cd "$media" && sha256sum --strict -c SOURCES.sha256 >/dev/null)
fi
case $role in
    radius)
        prior=$(realpath "${5:?completed loopback probe workspace required}")
        ssl=$(realpath "${6:?dedicated OpenSSL prefix required}")
        test "$(ip -o -4 address show dev radius0 | awk '{print $4}')" = 198.18.20.2/30
        cp -a "$prior/raddb" "$work/raddb"
        cd "$work/raddb"
        sed -i 's/127\.0\.0\.1/198.18.20.1/' clients.conf
        sed -i 's/127\.0\.0\.1/198.18.20.2/; s/port = 18120/port = 1812/;
                s/&TLS-Client-Cert-Common-Name == "supplicant-a"/& || \&TLS-Client-Cert-Common-Name == "supplicant-b"/' sites-enabled/probe
        sed -i "s|$prior/current.ocsp|$media/valid.ocsp|" mods-enabled/eap
        sed -i "s|$prior/decisions.jsonl|$work/decisions.jsonl|" mods-enabled/decisions
        export OPENSSL_CONF="$media/openssl-policy.cnf"
        export LD_LIBRARY_PATH="$ssl/lib:$(dirname "$(dirname "$binary")")/lib"
        "$binary" -C -l stdout -d "$PWD" > "$work/config-check.log" 2>&1
        exec timeout -k 5 180 "$binary" -f -l stdout -d "$PWD" > "$work/radius.log" 2>&1
        ;;
    switch)
        test "$(ip -o -4 address show dev radius0 | awk '{print $4}')" = 198.18.20.1/30
        for iface in lan-a lan-b; do
            test ! -e "/sys/class/net/$iface/master"
            test -z "$(ip -4 -o address show dev "$iface")"
            printf '%s\n' "interface=$iface" 'driver=wired' 'ieee8021x=1' \
                'own_ip_addr=198.18.20.1' 'auth_server_addr=198.18.20.2' 'auth_server_port=1812' \
                "auth_server_shared_secret=$(cat "$media/radius.secret")" \
                "nas_identifier=phase0-$iface" "ctrl_interface=$work/control" > "$work/$iface.conf"
        done
        "$binary" -v 2>&1 || test "$?" -eq 1
        sha256sum "$binary"
        exec timeout -k 5 150 "$binary" "$work/lan-a.conf" "$work/lan-b.conf" > "$work/hostapd.log" 2>&1
        ;;
    peer)
        export OPENSSL_CONF="$media/openssl-policy.cnf"
        cli=$(realpath "${5:?wpa_cli path required}")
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
        "$binary" -D wired -i access0 -c "$work/peer.conf" > "$work/peer.log" 2>&1 &
        peer=$!
        trap 'kill "$peer" 2>/dev/null || true; wait "$peer" 2>/dev/null || true' EXIT
        for attempt in {1..50}; do
            kill -0 "$peer"
            if [[ -S $work/control/access0 ]]; then break; fi
            sleep 0.1
        done
        ctl=("$cli" -p "$work/control" -i access0)
        state=$("${ctl[@]}" status)
        ! grep -qx 'EAP state=SUCCESS' <<< "$state" || exit 1
        "${ctl[@]}" enable_network 0 | grep -qx OK
        for attempt in {1..80}; do
            state=$("${ctl[@]}" status)
            if grep -qx 'EAP state=SUCCESS' <<< "$state"; then
                grep -E '^(EAP state|eap_tls_version|EAP TLS cipher|tls_session_reused)=' <<< "$state"
                grep -qx 'eap_tls_version=TLSv1.3' <<< "$state"
                grep -qx 'EAP TLS cipher=TLS_AES_128_GCM_SHA256' <<< "$state"
                grep -qx 'tls_session_reused=0' <<< "$state"
                exit 0
            fi
            sleep 0.2
        done
        grep -E 'CTRL-EVENT-EAP-' "$work/peer.log" | tail -12 >&2
        exit 1
        ;;
    *) exit 2 ;;
esac
