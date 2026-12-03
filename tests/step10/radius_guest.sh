#!/usr/bin/env bash
# Use only the dedicated RADIUS guest and its existing verified lab fixture.
set -euo pipefail
umask 077
binary=$(realpath "${1:?radius_controller required}")
work=$(realpath -m "${2:?new trial directory required}")
prior=$(realpath "${3:?dedicated STEP 09 fixture directory required}")
prefix=$(realpath "${4:?verified FreeRADIUS prefix required}")
ssl=$(realpath "${5:?dedicated OpenSSL prefix required}")
test "$(ip -o -4 address show dev radius0 | awk '{print $4}')" = 198.18.20.2/30
! ss -Hlun | grep -q '198.18.20.2:1812'
mkdir -m 700 "$work"
cp -a "$prior/raddb" "$work/raddb"
sed -i "s|$prior/decisions.jsonl|$work/decisions.jsonl|" "$work/raddb/mods-enabled/decisions"
printf '%s\n' "radiusd=$prefix/sbin/radiusd" "raddb=$work/raddb" \
    "results=$work/decisions.jsonl" > "$work/controller.conf"
export OPENSSL_CONF=/mnt/step07c/openssl-policy.cnf
export LD_LIBRARY_PATH="$ssl/lib:$prefix/lib"
export RLAB_TRIAL_ID=radius-smoke
{
    printf 'start\n'
    for i in {1..30}; do
        if ss -Hlun | grep -q '198.18.20.2:1812'; then
            printf '%s\n' 'UDP/1812 dedicated listener observed' > "$work/listener"
            break
        fi
        sleep .1
    done
    printf 'status\nresult\nstop\nstatus\nquit\n'
} | "$binary" "$work/controller.conf" > "$work/controller.log" 2>&1
grep -Fx 'UDP/1812 dedicated listener observed' "$work/listener"
grep -E '^server=|^registration_|"event":"child-launch"' "$work/controller.log"
grep -q '^server=ready-observed ' "$work/controller.log"
grep -q '^server=offline ' "$work/controller.log"
! ss -Hlun | grep -q '198.18.20.2:1812'
printf '%s\n' 'UDP/1812 closed after controller stop'
