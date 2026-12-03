#!/usr/bin/env bash
# Use the dedicated Supplicant A guest with its existing access0 and synthetic PKI.
set -euo pipefail
umask 077
binary=$(realpath "${1:?C supplicant required}")
wpa=$(realpath "${2:?verified wpa_supplicant required}")
prior=$(realpath "${3:?STEP 08 role-local config required}")
work=$(realpath -m "${4:?new trial directory required}")
test "$(ip -o -4 address show dev access0 | awk '{print $4}')" = 198.18.10.11/24
mkdir -m 700 "$work"
sed "s|^ctrl_interface=.*|ctrl_interface=$work/control|" "$prior" > "$work/wpa.conf"
export OPENSSL_CONF=/mnt/step07c/openssl-policy.cnf
export RLAB_TRIAL_ID=supp-smoke
"$wpa" -D wired -i access0 -c "$work/wpa.conf" > "$work/wpa.log" 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true' EXIT
for i in {1..50}; do
    kill -0 "$pid"
    if [[ -S $work/control/access0 ]]; then break; fi
    sleep .1
done
printf '%s\n' "control=$work/control/access0" 'interface=access0' \
    'local=198.18.10.11' 'peer=198.18.10.12' 'port=49100' > "$work/controller.conf"
printf '%s\n' status send start status stop status quit |
    "$binary" "$work/controller.conf" > "$work/controller.log" 2>&1
grep -E '^authentication=|^probe=|"event":"auth-state"' "$work/controller.log"
test "$(grep -Fxc 'authentication=idle' "$work/controller.log")" = 2
grep -Fxq 'probe=blocked' "$work/controller.log"
grep -Fxq 'authentication=requested' "$work/controller.log"
