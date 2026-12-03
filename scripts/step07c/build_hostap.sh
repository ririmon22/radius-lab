#!/usr/bin/env bash
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only ISO required}")
work=$(realpath -m "${2:?new output required}")
ssl=$(realpath "${3:?dedicated OpenSSL prefix required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
mkdir -m 700 "$work"
exec > >(tee "$work/build.log") 2>&1
set -x
(cd "$media" && sha256sum --strict -c SOURCES.sha256)
cd "$work"
tar -xzf "$media/hostapd-2.12.1.tar.gz"
tar -xzf "$media/wpa_supplicant-2.12.tar.gz"
cd hostapd-2.12.1/hostapd
cat > .config <<'CONFIG'
CONFIG_DRIVER_WIRED=y
CONFIG_CTRL_IFACE=y
CONFIG_TLS=openssl
CONFIG_EAP=y
CONFIG_EAP_TLS=y
CONFIG_RADIUS_SERVER=y
CONFIG
printf 'CFLAGS += -I%s/include\nLIBS += -L%s/lib -Wl,-rpath,%s/lib\n' "$ssl" "$ssl" "$ssl" >> .config
make -j2 hostapd
cd "$work/wpa_supplicant-2.12/wpa_supplicant"
test "$(grep -c 'wpa_debug_show_keys = 1;' eapol_test.c)" = 1
sed -i 's/wpa_debug_show_keys = 1;/wpa_debug_show_keys = 0;/' eapol_test.c
cat > .config <<'CONFIG'
CONFIG_DRIVER_WIRED=y
CONFIG_CTRL_IFACE=y
CONFIG_TLS=openssl
CONFIG_EAP_TLS=y
CONFIG_EAP_TLSV1_3=y
CONFIG_IEEE8021X_EAPOL=y
CONFIG_EAPOL_TEST=y
CONFIG
printf 'CFLAGS += -I%s/include\nLIBS += -L%s/lib -Wl,-rpath,%s/lib\n' "$ssl" "$ssl" "$ssl" >> .config
make -j2 eapol_test wpa_supplicant wpa_cli
sha256sum "$work/hostapd-2.12.1/hostapd/hostapd" ./eapol_test
ldd "$work/hostapd-2.12.1/hostapd/hostapd"
ldd ./eapol_test
