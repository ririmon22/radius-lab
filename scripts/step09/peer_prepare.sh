#!/usr/bin/env bash
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only medium required}")
work=$(realpath -m "${2:?new private directory required}")
source=$(realpath "${3:?existing supplicant source tree required}")
prior=$(realpath "${4:?previous role-local STEP 08 configuration required}")
mkdir -m 700 "$work"
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
(cd "$media" && sha256sum --strict -c SOURCES.sha256 >/dev/null)
cc -D_DEFAULT_SOURCE -DCONFIG_CTRL_IFACE -DCONFIG_CTRL_IFACE_UNIX \
    -I "$source/src" -I "$source/src/utils" -I "$source/src/common" \
    "$media/eap_control_probe.c" "$source/src/common/wpa_ctrl.c" "$source/src/utils/os_unix.c" -o "$work/probe"
sed "s|^ctrl_interface=.*|ctrl_interface=$work/control|" "$prior" > "$work/peer.conf"
export OPENSSL_CONF="$media/openssl-policy.cnf"
exec "$source/wpa_supplicant/wpa_supplicant" -D wired -i access0 -c "$work/peer.conf" > "$work/peer.log" 2>&1
