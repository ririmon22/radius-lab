#!/usr/bin/env bash
# Dedicated A/B guest. Use the verified STEP 07-B archive on read-only media.
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only ISO mount required}")
work=$(realpath -m "${2:?new build directory required}")
ssl=$(realpath "${3:?dedicated OpenSSL prefix required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
archive="$media/wpa_supplicant-2.12.tar.gz"
printf '%s  %s\n' 08e23937e16d0155e55cab2b51f51fbe10d80a1aa91c4e15442645059b737ef6 "$archive" |
    sha256sum --strict -c
pkg-config --modversion libnl-3.0 libnl-genl-3.0 libnl-route-3.0
test -f "$ssl/include/openssl/ssl.h"
test -f "$ssl/lib/libssl.so.3"
mkdir -m 700 "$work"
tar -xzf "$archive" -C "$work"
cd "$work/wpa_supplicant-2.12/wpa_supplicant"
cat > .config <<'CONFIG'
CONFIG_DRIVER_WIRED=y
CONFIG_DRIVER_MACSEC_LINUX=y
CONFIG_MACSEC=y
CONFIG_LIBNL32=y
CONFIG_CTRL_IFACE=y
CONFIG_TLS=openssl
CONFIG_EAP_TLS=y
CONFIG_EAP_TLSV1_3=y
CONFIG_IEEE8021X_EAPOL=y
CONFIG
printf 'CFLAGS += -I%s/include\nLIBS += -L%s/lib -Wl,-rpath,%s/lib\n' "$ssl" "$ssl" "$ssl" >> .config
make -j2 wpa_supplicant
sha256sum wpa_supplicant
ldd ./wpa_supplicant
