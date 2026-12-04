#!/usr/bin/env bash
# Create a separate fault-injection peer. Never deploy this binary as a normal peer.
set -euo pipefail
umask 077
peer_tree=$(realpath "${1:?built wpa_supplicant-2.12 source tree required}")
fault_tree=$(realpath -m "${2:?new fault tree required}")
test -x "$peer_tree/wpa_supplicant/eapol_test"
mkdir -m 700 "$fault_tree"
cp -a "$peer_tree/." "$fault_tree/"
source_file="$fault_tree/src/eap_peer/eap_teap.c"
needle=$'\tdata->binding_verified = true;'
test "$(grep -Fxc "$needle" "$source_file")" -eq 1
sed -i '/data->binding_verified = true;/i\
\	((struct teap_tlv_crypto_binding *) pos)->msk_compound_mac[0] ^= 1;\
\	((struct teap_tlv_crypto_binding *) pos)->emsk_compound_mac[0] ^= 1;\
\	wpa_printf(MSG_INFO, "RLAB test: corrupted Compound MAC");' "$source_file"
make -C "$fault_tree/wpa_supplicant" -j2 wpa_supplicant eapol_test
sha256sum "$fault_tree/wpa_supplicant/wpa_supplicant" "$fault_tree/wpa_supplicant/eapol_test"
