#!/usr/bin/env bash
# Run as root in the dedicated Switch guest. All link changes are inside new namespaces.
set -euo pipefail
probe=$(realpath "${1:?kernel_lease binary required}")
stage=$(realpath "${2:?existing private Netfilter stage required}")
ns="rlab10-$$"
bridge="$ns-s"
a="$ns-a"
b="$ns-b"
made=()
cleanup() {
    for space in "${made[@]}"; do ip netns del "$space"; done
}
trap cleanup EXIT
for space in "$bridge" "$a" "$b"; do
    ip netns add "$space"
    made+=("$space")
done
ip -n "$bridge" link add brtest type bridge
for pair in "a $a 1" "b $b 2"; do
    read -r side peer number <<< "$pair"
    ip -n "$bridge" link add "port$side" type veth peer name endpoint netns "$peer"
    ip -n "$bridge" link set "port$side" master brtest
    ip -n "$bridge" link set "port$side" up
    ip -n "$peer" link set endpoint address "02:00:00:00:00:0$number"
    ip -n "$peer" address add "192.0.2.$number/24" dev endpoint
    ip -n "$peer" link set endpoint up
done
ip -n "$bridge" link set brtest up
run=(ip netns exec "$bridge" env "LD_LIBRARY_PATH=$stage/usr/lib/x86_64-linux-gnu")
nft="$stage/usr/sbin/nft"
if [[ $# == 3 ]]; then
    controller=$(realpath "$3")
    config=$(mktemp)
    trap 'rm -f -- "$config"; cleanup' EXIT
    cat > "$config" <<'CONFIG'
bridge=brtest
port_a=porta
port_b=portb
mac_a=02:00:00:00:00:01
mac_b=02:00:00:00:00:02
control_a=/run/rlab10-test-absent/a
control_b=/run/rlab10-test-absent/b
radius_session_seconds=300
CONFIG
    output=$(printf 'status\nquit\n' | "${run[@]}" "$controller" "$config")
    printf '%s\n' "$output"
    grep -q 'admission_a=unknown admission_b=unknown transfer=closed lease_ms=0' <<< "$output"
    grep -q 'chains=3 rules=8 packets_a_b=0 packets_b_a=0' <<< "$output"
    "${run[@]}" "$nft" delete table bridge rlab10
fi
"${run[@]}" "$probe"
ip netns exec "$a" ping -c 1 -W 1 192.0.2.2
ip netns exec "$b" ping -c 1 -W 1 192.0.2.1
"${run[@]}" "$nft" -j list table bridge rlab10
sleep 3
for pair in "$a 2" "$b 1"; do
    read -r peer address <<< "$pair"
    result=0
    ip netns exec "$peer" ping -c 1 -W 1 "192.0.2.$address" || result=$?
    test "$result" = 1
done
set_json=$("${run[@]}" "$nft" -j list set bridge rlab10 permission)
printf '%s\n' "$set_json" | python3 -c 'import json, sys
sets = [item["set"] for item in json.load(sys.stdin)["nftables"] if "set" in item]
assert len(sets) == 1 and not sets[0].get("elem")'
printf '%s\n' "$set_json"
puts='expired lease: both directions blocked after writer exit'
printf '%s\n' "$puts"

# Reuse the isolated ports for the protected profile after the plain lease test.
"${run[@]}" "$nft" delete table bridge rlab10
"${run[@]}" "$probe" --protected
