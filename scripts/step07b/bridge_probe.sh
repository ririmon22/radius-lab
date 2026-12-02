#!/usr/bin/env bash
# Run as root in the dedicated guest after booting the verified kernel.
set -euo pipefail
kernel=${1:?approved running kernel ABI required}
stage=$(realpath "${2:?Netfilter build staging directory required}")
fixture=$(realpath "${3:?directory containing netlink_probe.c required}")
test "$(uname -r)" = "$kernel"
nft="$stage/usr/sbin/nft"
work=$(mktemp -d /tmp/rlab07b-bridge.XXXXXXXX)
ns=${work##*/}
tx="$ns-tx"
rx="$ns-rx"
monitor=
cleanup() {
    if [[ -n $monitor ]]; then kill "$monitor" 2>/dev/null || true; wait "$monitor" 2>/dev/null || true; fi
    for space in "$ns" "$tx" "$rx"; do ip netns del "$space" 2>/dev/null || true; done
    rm -rf -- "$work"
}
trap cleanup EXIT
export LD_LIBRARY_PATH="$stage/usr/lib/x86_64-linux-gnu"
cc -Wall -Wextra -I "$stage/usr/include" "$fixture/netlink_probe.c" \
    -L "$LD_LIBRARY_PATH" -lmnl -lnftnl -o "$work/netlink_probe"
for space in "$ns" "$tx" "$rx"; do ip netns add "$space"; done
ip -n "$ns" link add labbr type bridge
ip -n "$ns" link add porta type veth peer name endpoint netns "$tx"
ip -n "$ns" link add portb type veth peer name endpoint netns "$rx"
ip -n "$ns" link set porta master labbr
ip -n "$ns" link set portb master labbr
ip -n "$ns" monitor link > "$work/link.log" &
monitor=$!
sleep 0.2
for link in labbr porta portb; do ip -n "$ns" link set "$link" up; done
ip -n "$tx" addr add 192.0.2.1/30 dev endpoint
ip -n "$rx" addr add 192.0.2.2/30 dev endpoint
ip -n "$tx" link set endpoint up
ip -n "$rx" link set endpoint up
ip -n "$ns" -j -d link show labbr
grep -m 1 'porta' "$work/link.log"
ip netns exec "$tx" ping -c 2 -W 1 192.0.2.2
ip netns exec "$ns" "$nft" add table bridge lab07b
ip netns exec "$ns" "$nft" add chain bridge lab07b forward '{ type filter hook forward priority 0; policy drop; }'
ip netns exec "$ns" "$nft" add rule bridge lab07b forward counter drop
ip netns exec "$ns" timeout 15 "$work/netlink_probe"
if ip netns exec "$tx" ping -c 2 -W 1 192.0.2.2; then exit 1; fi
ip netns exec "$ns" "$nft" -j list table bridge lab07b > "$work/counters.json"
cat "$work/counters.json"
python3 -c 'import json,sys; rules=json.load(sys.stdin)["nftables"]; assert any(e.get("counter",{}).get("packets",0) >= 2 for r in rules for e in r.get("rule",{}).get("expr",[]))' < "$work/counters.json"
ip netns exec "$ns" "$nft" delete table bridge lab07b
ip netns exec "$tx" ping -c 2 -W 1 192.0.2.2
