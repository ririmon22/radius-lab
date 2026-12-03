#!/usr/bin/env bash
# Switch guest only. Run after dedicated hostapd has bound both access ports.
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only ISO required}")
work=$(realpath -m "${2:?new private state directory required}")
nft=$(realpath "${3:?verified nftables binary required}")
test "$(ip -o -4 address show dev radius0 | awk '{print $4}')" = 198.18.20.1/30
test "$(sysctl -n net.ipv4.ip_forward)" = 0
test "$(sysctl -n net.ipv6.conf.all.forwarding)" = 0
test -z "$("$nft" list tables)"
test -z "$(ip -o link show type bridge)"
for port in lan-a lan-b radius0; do test ! -e "/sys/class/net/$port/master"; done
mkdir -m 700 "$work"
cp "$media"/{datapath.nft,guard.py} "$work/"
"$nft" -f "$work/datapath.nft"
# This bridge is new and remains closed if attachment fails.
ip link add br-rlab09 type bridge
ip link set lan-a master br-rlab09
ip link set lan-b master br-rlab09
ip link set br-rlab09 up
ip -j -d link show master br-rlab09 > "$work/ports.json"
"$nft" -j list table bridge rlab09 > "$work/initial-rules.json"
