#!/usr/bin/env bash
# Isolated RADIUS VM. Reuse the STEP 09 identity policy and TLS settings.
set -euo pipefail
umask 077
work=${1:?new private directory required}
mode=${2:?allow, deny-b or expire required}
controller=${3:-}
media=/mnt/step07c
prior=/home/lab/step09-trial08/radius
ssl=/home/lab/step07c/openssl
prefix=/home/lab/step07c-fr-02/install
case "$mode" in allow|deny-b|expire) ;; *) exit 2 ;; esac
test "$(ip -o -4 address show dev radius0 | awk '{print $4}')" = 198.18.20.2/30
! ss -Hlun | grep -q '198.18.20.2:1812'
mkdir -m 700 "$work"
cp -a "$prior/raddb" "$work/raddb"
sed -i "s|$prior/decisions.jsonl|$work/decisions.jsonl|" "$work/raddb/mods-enabled/decisions"
python3 - "$work/raddb/sites-enabled/probe" "$media/radius-admission-post-auth.conf.example" "$mode" <<'PY'
from pathlib import Path
import sys

site, fragment = map(Path, sys.argv[1:3])
policy = fragment.read_text()
if sys.argv[3] == "deny-b":
    policy = policy.replace('"phase0-lan-b"', '"fixture-denied-port"')
if sys.argv[3] == "expire":
    policy = policy.replace("Session-Timeout := 300", "Session-Timeout := 30")
text = site.read_text()
body = " post-auth {\n"
assert text.count(body) == 1
site.write_text(text.replace(body, body + policy, 1))
PY
export OPENSSL_CONF="$media/openssl-policy.cnf"
export LD_LIBRARY_PATH="$ssl/lib:$prefix/lib"
"$prefix/sbin/radiusd" -C -l stdout -d "$work/raddb" > "$work/config-check.log" 2>&1
if [[ -n $controller ]]; then
    printf '%s\n' "radiusd=$prefix/sbin/radiusd" "raddb=$work/raddb" \
        "results=$work/decisions.jsonl" > "$work/controller.conf"
    exec stdbuf -oL "$controller" "$work/controller.conf"
fi
exec timeout -k 5 200 "$prefix/sbin/radiusd" -f -l stdout -d "$work/raddb" > "$work/radius.log" 2>&1
