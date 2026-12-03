#!/usr/bin/env bash
# Verify the official signed source archives before adding them to a lab ISO.
set -euo pipefail
umask 077
directory=$(realpath "${1:?archive directory required}")
cd "$directory"
mkdir -m 700 verification
gpg --batch --dearmor -o verification/packages.gpg key.asc
for archive in freeradius-server-4.0~alpha1.tar.gz freeradius-server-3.2.11.tar.gz; do
    gpgv --keyring "$directory/verification/packages.gpg" --status-fd 1 \
        "$archive.sig" "$archive" > "verification/$archive.status"
    awk '
        $2 == "VALIDSIG" && $NF == "BF2384EC6938B9744B03E2A620E37C25995B4F85" { valid = 1 }
        $2 ~ /^(BADSIG|ERRSIG|EXPSIG|EXPKEYSIG|REVKEYSIG)$/ { failed = 1 }
        END { exit (!valid || failed) }' "verification/$archive.status"
done
sha256sum --strict -c <<'DIGESTS'
321e3474bd1ed010943a30a39e06e863d28a6cf6495e2cda3511f09eed3c048f  freeradius-server-4.0~alpha1.tar.gz
6cc6be535ca33ad13080b7d4114b75f810a946f11ae0788f54557a271066b114  freeradius-server-3.2.11.tar.gz
DIGESTS
