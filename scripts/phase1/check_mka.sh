#!/usr/bin/env bash
# Run as root inside a dedicated endpoint guest. Both peers live in one new
# network namespace and use only a private veth pair.
set -euo pipefail
umask 077
wpa=$(realpath "${1:?MKA-enabled wpa_supplicant required}")
ssl=$(realpath "${2:?dedicated openssl executable required}")
work=$(realpath -m "${3:?new trial directory required}")
mkdir -m 700 "$work"
ns="rlab-mka-$$"
ip netns add "$ns"
pids=()
cleanup() {
    for pid in "${pids[@]}"; do kill "$pid" 2>/dev/null || true; done
    for pid in "${pids[@]}"; do wait "$pid" 2>/dev/null || true; done
    ip netns del "$ns"
}
trap cleanup EXIT
ip -n "$ns" link add mk-a type veth peer name mk-b
cak=$("$ssl" rand -hex 16)
ckn=$("$ssl" rand -hex 32)
for side in a b; do
    ip -n "$ns" link set "mk-$side" up
    printf 'ap_scan=0\nnetwork={\nkey_mgmt=NONE\nmacsec_policy=1\neapol_flags=0\nmka_cak=%s\nmka_ckn=%s\n}\n' \
        "$cak" "$ckn" > "$work/$side.conf"
    ip netns exec "$ns" "$wpa" -D macsec_linux -i "mk-$side" -c "$work/$side.conf" \
        > "$work/$side.log" 2>&1 &
    pids+=("$!")
done
unset cak ckn
for ((attempt=0; attempt<25; attempt++)); do
    for pid in "${pids[@]}"; do kill -0 "$pid"; done
    # ip macsec may include sensitive fields. Emit counts only.
    read -r tx rx < <(ip netns exec "$ns" ip macsec show | awk '
        /^[[:space:]]+TXSC:/ { direction="tx"; next }
        /^[[:space:]]+RXSC:/ { direction="rx"; next }
        /^[[:space:]]+[0-3]: PN .*state on/ { count[direction]++ }
        END { print count["tx"]+0, count["rx"]+0 }')
    if ((tx >= 2 && rx >= 2)); then
        printf 'namespace MKA: active TX SA=%s RX SA=%s\n' "$tx" "$rx"
        exit 0
    fi
    sleep 1
done
printf 'namespace MKA timeout: active TX SA=%s RX SA=%s\n' "$tx" "$rx" >&2
exit 1
