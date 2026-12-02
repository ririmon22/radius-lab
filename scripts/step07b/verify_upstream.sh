#!/usr/bin/env bash
# Verify downloaded archives against pinned vendor fingerprints and input digests.
set -euo pipefail
umask 077
directory=$(realpath "${1:?upstream input directory required}")
cd "$directory"
mkdir -m 700 verified-keys
# The public keys must be the vendor-published openssl-pubkeys.asc and hostap-key.asc.
for name in openssl-pubkeys hostap-key; do
    gpg --batch --dearmor --output "verified-keys/$name.gpg" "$name.asc"
done
verify() {
    local artifact=$1 primary=$2
    gpgv --keyring "$directory/verified-keys/openssl-pubkeys.gpg" \
        --keyring "$directory/verified-keys/hostap-key.gpg" --status-fd 1 \
        "$artifact.asc" "$artifact" > "$artifact.verified-status"
    awk -v primary="$primary" '
        $1 == "[GNUPG:]" && $2 == "VALIDSIG" && $NF == primary { match_key = 1 }
        $1 == "[GNUPG:]" && $2 ~ /^(BADSIG|ERRSIG|EXPSIG|EXPKEYSIG|REVKEYSIG)$/ { failed = 1 }
        END { exit (!match_key || failed) }' "$artifact.verified-status"
}
verify openssl-3.5.10.tar.gz B146647E45A7B33947AB226B2A2C87D161692D40
verify hostapd-2.12.1.tar.gz EC4AA0A991A5F2464582D52D2B6EF432EFC895FA
verify wpa_supplicant-2.12.tar.gz EC4AA0A991A5F2464582D52D2B6EF432EFC895FA
sha256sum --strict -c <<'DIGESTS'
809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03  openssl-3.5.10.tar.gz
994bfae6b4277401eb34a605c8183505408ee85eda4d9648366a4300aa04931c  hostapd-2.12.1.tar.gz
08e23937e16d0155e55cab2b51f51fbe10d80a1aa91c4e15442645059b737ef6  wpa_supplicant-2.12.tar.gz
DIGESTS
