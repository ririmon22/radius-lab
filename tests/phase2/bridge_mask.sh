#!/usr/bin/env bash
# Run in the dedicated Switch guest; all devices live in a private namespace.
set -euo pipefail
umask 077
binary=$(realpath "${1:?integrated controller required}")
nft=$(realpath "${3:?nft diagnostic executable required}")
work=$(realpath -m "${2:?new result directory required}")
mkdir -m 700 "$work"
ns="rlab-mask-$$"
ip netns add "$ns"
pid=
cleanup() {
    if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
    ip netns del "$ns"
}
trap cleanup EXIT
ip -n "$ns" link add br-mask type bridge group_fwd_mask 16
ip -n "$ns" link add pa type veth peer name da
ip -n "$ns" link add pb type veth peer name db
printf '%s\n' bridge=br-mask port_a=pa port_b=pb mac_a=02:00:00:00:00:01 \
    mac_b=02:00:00:00:00:02 "control_a=$work/absent-a" "control_b=$work/absent-b" \
    radius_session_seconds=300 > "$work/switch.conf"
mask() { ip netns exec "$ns" cat /sys/class/net/br-mask/bridge/group_fwd_mask; }

for mode in restore conflict; do
    mkfifo -m 600 "$work/$mode.fifo"
    exec 8<>"$work/$mode.fifo"
    ip netns exec "$ns" "$binary" "$work/switch.conf" --protected <&8 >"$work/$mode.log" 2>&1 &
    pid=$!
    for ((attempt=0; attempt<30; attempt++)); do
        kill -0 "$pid"
        if [[ $(mask) == 0x18 ]]; then break; fi
        sleep .1
    done
    [[ $(mask) == 0x18 ]]
    if [[ $mode == restore ]]; then
        printf 'quit\n' >&8
        wait "$pid"
        [[ $(mask) == 0x10 ]]
    else
        ip -n "$ns" link set br-mask type bridge group_fwd_mask 32
        code=0
        wait "$pid" || code=$?
        [[ $code == 1 && $(mask) == 0x20 ]]
        grep -Fxq 'protected bridge mask restoration unverified' "$work/$mode.log"
    fi
    pid=
    exec 8>&-
    printf '%s: resulting bridge mask %s\n' "$mode" "$(mask)"
    if [[ $mode == restore ]]; then
        ip netns exec "$ns" "$nft" delete table bridge rlab10
    fi
done
