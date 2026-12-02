#!/usr/bin/env bash
# Run as root in the dedicated guest. The fixture has no uplink or RADIUS peer.
set -euo pipefail
umask 077
media=$(realpath "${1:?ISO mount required}")
work=$(realpath "${2:?completed build directory required}")
role=${3:?switch or supplicant required}
case $role in
    switch) name=hostapd; version=2.12.1 ;;
    supplicant) name=wpa_supplicant; version=2.12 ;;
    *) exit 2 ;;
esac
source="$work/$name-$version"
binary="$source/$name/$name"
fixture=$(mktemp -d /tmp/rlab07b.XXXXXXXX)
namespace=${fixture##*/}
daemon=
cleanup() {
    if [[ -n $daemon ]]; then
        kill "$daemon" 2>/dev/null || true
        wait "$daemon" 2>/dev/null || true
    fi
    ip netns del "$namespace" 2>/dev/null || true
    rm -rf -- "$fixture"
}
trap cleanup EXIT
cc -DCONFIG_CTRL_IFACE -DCONFIG_CTRL_IFACE_UNIX -I "$source/src" -I "$source/src/utils" \
    -I "$source/src/common" "$media/ctrl_probe.c" "$source/src/common/wpa_ctrl.c" \
    "$source/src/utils/os_unix.c" -o "$fixture/probe"
ip netns add "$namespace"
ip -n "$namespace" link add port0 type veth peer name port1
ip -n "$namespace" link set lo up
ip -n "$namespace" link set port0 up
ip -n "$namespace" link set port1 up
case $role in
    switch)
        enter=(ip netns exec "$namespace")
        printf '%s\n' 'interface=port0' 'driver=wired' "ctrl_interface=$fixture/ctrl" \
            'ieee8021x=1' 'own_ip_addr=127.0.0.1' \
            'auth_server_addr=127.0.0.1' 'auth_server_port=1812' \
            "auth_server_shared_secret=$("$work/openssl/bin/openssl" rand -hex 24)" > "$fixture/daemon.conf"
        "${enter[@]}" "$binary" "$fixture/daemon.conf" > "$fixture/daemon.log" 2>&1 &
        ;;
    supplicant)
        enter=(nsenter "--net=/run/netns/$namespace" --)
        printf '%s\n' "ctrl_interface=$fixture/ctrl" 'ap_scan=0' > "$fixture/daemon.conf"
        "${enter[@]}" "$binary" -D wired -i port0 -c "$fixture/daemon.conf" \
            > "$fixture/daemon.log" 2>&1 &
        ;;
esac
daemon=$!
for attempt in {1..40}; do
    if [[ -S $fixture/ctrl/port0 ]]; then break; fi
    if ! kill -0 "$daemon"; then
        cat "$fixture/daemon.log" >&2
        exit 1
    fi
    sleep 0.1
done
stat -c 'socket mode=%a owner=%U group=%G' "$fixture/ctrl/port0"
"${enter[@]}" "$fixture/probe" "$fixture/ctrl/port0"
grep -E '/lib(ssl|crypto)\.so' "/proc/$daemon/maps" | awk '{print $NF}' | sort -u
