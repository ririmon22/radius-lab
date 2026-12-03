#!/usr/bin/env bash
# Port the upstream NULL-filename guard for an initialization-only retest.
# The original installed binaries and the OCSP compile guards stay intact.
set -euo pipefail
umask 077
work=$(realpath "${1:?alpha build directory required}")
diagnostics="$work/allocator-diagnostic"
mkdir -m 700 "$diagnostics"
exec > >(tee "$diagnostics/diagnostic.log") 2>&1
ssl="$work/openssl"
source="$work/freeradius-server-4.0~alpha1"
original="$work/radius"
addr2line -f -e "$original/lib/libfreeradius-tls.so" 0xcf2a
sha256sum "$original/sbin/radiusd" "$original/lib/libfreeradius-tls.so" "$ssl/bin/openssl"
ldd "$original/lib/libfreeradius-tls.so"
cp "$source/src/lib/tls/base.c" "$diagnostics/base.c.original"
python3 - "$source/src/lib/tls/base.c" <<'PY'
from pathlib import Path
import sys
path = Path(sys.argv[1])
text = path.read_text()
anchor = "\tstatic char const *async_file;\n\tvoid *chunk;\n"
guard = """
	if (!file) {
		chunk = talloc_array(ssl_talloc_ctx, uint8_t, len);
#ifndef NDEBUG
		talloc_set_name(chunk, "fr_openssl_talloc");
#endif
		return chunk;
	}
"""
if text.count(anchor) != 1 or guard in text:
    raise SystemExit("unexpected allocator source")
path.write_text(text.replace(anchor, anchor + guard, 1))
PY
cd "$source"
export LD_LIBRARY_PATH="$ssl/lib:$original/lib"
make -j2 > "$diagnostics/rebuild.log" 2>&1
library=$(find build -type f -name libfreeradius-tls.so -print -quit)
test -n "$library"
cp "$library" "$diagnostics/libfreeradius-tls.so"
if nm -D "$diagnostics/libfreeradius-tls.so" | grep -q fr_tls_ocsp_staple_cb; then
    exit 1
fi
printf '%s\n' 'OCSP staple callback export absent'
export LD_LIBRARY_PATH="$diagnostics:$ssl/lib:$original/lib"
ldd "$original/sbin/radiusd" | grep -E 'libfreeradius-tls|libssl|libcrypto'
ulimit -c 0
"$original/sbin/radiusd" -v
