#!/usr/bin/env bash
# Auxiliary netdev check. ovs-vswitchd's discovery can autoload openvswitch
# even with no system datapath. Review the guest kernel ABI before repeating.
set -euo pipefail
umask 077
prefix=$(realpath "${1:?OVS install prefix required}")
probe=$(realpath "${2:?OpenFlow probe script required}")
export PATH="$prefix/bin:$prefix/sbin:$PATH"
work=$(mktemp -d /tmp/rlab07b-of.XXXXXXXX)
export OVS_RUNDIR="$work"
ns=${work##*/}
db=
switch=
cleanup() {
    for pid in "$switch" "$db"; do
        if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
    done
    ip netns del "$ns" 2>/dev/null || true
    rm -rf -- "$work"
}
trap cleanup EXIT
test -c /dev/net/tun
ip netns add "$ns"
ip -n "$ns" link set lo up
ovsdb-tool create "$work/conf.db" "$prefix/share/openvswitch/vswitch.ovsschema"
ovsdb-server --remote="punix:$work/db.sock" --unixctl="$work/control-db" "$work/conf.db" &
db=$!
for attempt in {1..40}; do
    if [[ -S $work/db.sock ]]; then break; fi
    kill -0 "$db"
    sleep 0.1
done
ovs-vsctl --timeout=5 --db="unix:$work/db.sock" --no-wait init
ovs-vsctl --timeout=5 --db="unix:$work/db.sock" --no-wait add-br brlab -- \
    set Bridge brlab datapath_type=netdev fail_mode=secure protocols=OpenFlow13
ip netns exec "$ns" ovs-vswitchd --unixctl="$work/control-switch" "unix:$work/db.sock" &
switch=$!
for attempt in {1..50}; do
    if [[ -S $work/brlab.mgmt ]]; then break; fi
    kill -0 "$switch"
    sleep 0.1
done
python3 "$probe" "$work/brlab.mgmt"
ovs-ofctl -O OpenFlow13 add-flow "unix:$work/brlab.mgmt" 'table=0,priority=0,actions=drop'
ovs-ofctl -O OpenFlow13 dump-flows "unix:$work/brlab.mgmt" | tee "$work/flows.log"
grep -q 'priority=0 actions=drop' "$work/flows.log"
