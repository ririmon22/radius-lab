#!/usr/bin/env bash
# Test the local control-plane socket while the kernel datapath is held.
set -euo pipefail
umask 077
prefix=$(realpath "${1:?OVS install prefix required}")
export PATH="$prefix/bin:$prefix/sbin:$PATH"
work=$(mktemp -d /tmp/rlab07b-ovs.XXXXXXXX)
server=
cleanup() {
    if [[ -n $server ]]; then kill "$server" 2>/dev/null || true; wait "$server" 2>/dev/null || true; fi
    rm -rf -- "$work"
}
trap cleanup EXIT
schema="$prefix/share/openvswitch/vswitch.ovsschema"
ovsdb-tool create "$work/conf.db" "$schema"
ovsdb-server --remote="punix:$work/db.sock" --unixctl="$work/control" "$work/conf.db" &
server=$!
for attempt in {1..40}; do
    if [[ -S $work/db.sock ]]; then break; fi
    kill -0 "$server"
    sleep 0.1
done
ovsdb-client get-schema-version "unix:$work/db.sock" Open_vSwitch
ovsdb-client transact "unix:$work/db.sock" \
    '["Open_vSwitch",{"op":"insert","table":"Open_vSwitch","row":{"external_ids":["map",[["build-probe","step07b"]]]}}]'
response=$(ovsdb-client transact "unix:$work/db.sock" \
    '["Open_vSwitch",{"op":"select","table":"Open_vSwitch","where":[],"columns":["external_ids"]}]')
printf '%s\n' "$response"
python3 -c 'import json,sys; assert json.load(sys.stdin)[0]["rows"][0]["external_ids"] == ["map", [["build-probe", "step07b"]]]' <<< "$response"
