#!/usr/bin/env bash
# Lab-only build. Preserve the signed-source baseline and its ordinary binary.
set -euo pipefail
umask 077
source_tree=$(realpath "${1:?existing Phase 1 source tree required}")
work=$(realpath -m "${2:?new build directory required}")
mkdir -m 700 "$work"
cp -a "$source_tree/." "$work/"
cd "$work"
python3 - <<'PYCODE'
from pathlib import Path
path = Path("wpa_supplicant/ctrl_iface.c")
text = path.read_text()
changes = {
    '#include "crypto/tls.h"': '#include "crypto/tls.h"\n'
    '#ifdef RLAB_MKA_REKEY_TEST\n#include "pae/ieee802_1x_kay.h"\n#endif',
    '\t} else if (os_strcmp(buf, "REASSOCIATE") == 0) {':
    '#ifdef RLAB_MKA_REKEY_TEST\n'
    '\t} else if (os_strcmp(buf, "RLAB_MKA_REKEY") == 0) {\n'
    '\t\tif (ieee802_1x_kay_new_sak(wpa_s->kay))\n'
    '\t\t\treply_len = -1;\n#endif\n'
    '\t} else if (os_strcmp(buf, "REASSOCIATE") == 0) {',
}
for original, amended in changes.items():
    if text.count(original) != 1:
        raise ValueError("unexpected wpa_supplicant source")
    text = text.replace(original, amended, 1)
path.write_text(text)
PYCODE
cd wpa_supplicant
make clean
printf '\nCFLAGS += -DRLAB_MKA_REKEY_TEST\n' >> .config
make -j2 wpa_supplicant wpa_cli
sha256sum wpa_supplicant
