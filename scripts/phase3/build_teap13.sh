#!/usr/bin/env bash
# Build an isolated TEAP profile from previously verified source archives.
set -euo pipefail
umask 077
repo=$(cd "$(dirname "$0")/../.." && pwd)
role=${1:?peer, peer-prepared, or server required}
archive=$(realpath "${2:?verified source archive required}")
work=$(realpath -m "${3:?new build directory required}")
ssl=${4:-}
prepared=0
case "$role" in
    peer|peer-prepared)
        tree=wpa_supplicant-2.12
        digest=08e23937e16d0155e55cab2b51f51fbe10d80a1aa91c4e15442645059b737ef6
        patch_name=wpa-2.12-teap13.patch
        target=src/crypto
        evidence_patch=wpa-2.12-evidence.patch
        cak_patch=wpa-2.12-cak.patch
        if [[ $role == peer-prepared ]]; then
            prepared=1
            digest=${5:?SHA-256 of the prepared peer archive required}
            [[ $digest =~ ^[0-9a-f]{64}$ ]]
            role=peer
        fi
        ;;
    server)
        tree=freeradius-server-3.2.11
        digest=6cc6be535ca33ad13080b7d4114b75f810a946f11ae0788f54557a271066b114
        patch_name=freeradius-3.2.11-teap13.patch
        target=src/modules/rlm_eap/types/rlm_eap_teap
        evidence_patch=freeradius-3.2.11-evidence.patch
        cak_patch=freeradius-3.2.11-cak.patch
        ;;
    *) exit 2 ;;
esac
printf '%s  %s\n' "$digest" "$archive" | sha256sum --strict -c
mkdir -m 700 "$work"
tar -xzf "$archive" -C "$work"
cd "$work/$tree"
if [[ $prepared == 0 ]]; then
    patch --batch --forward --fuzz=0 -p1 < "$repo/patches/phase3/$patch_name"
    if [[ $role == server ]]; then
        for name in ocsp-staple protected-success; do
            patch --batch --forward --fuzz=0 -p1 < "$repo/scripts/step07c/freeradius-3.2.11-$name.patch"
        done
    fi
    if [[ ${RLAB_TEAP_PHASE4_BUILD:-0} == 1 || ${RLAB_TEAP_PHASE5_BUILD:-0} == 1 ]]; then
        patch --batch --forward --fuzz=0 -p1 < "$repo/patches/phase4/$evidence_patch"
        for name in evidence exchange registry teap_policy; do
            cp "$repo/src/attestation/$name.c" "$repo/src/attestation/$name.h" "$target/"
        done
        cp "$repo/src/attestation/teap_experimental.h" "$target/"
    fi
    if [[ ${RLAB_TEAP_PHASE5_BUILD:-0} == 1 ]]; then
        patch --batch --forward --fuzz=0 -p1 < "$repo/patches/phase5/$cak_patch"
        for name in pair cak generation cak_wire cak_frame cak_peer rendezvous pair_worker pair_exchange; do
            cp "$repo/src/attestation/$name.c" "$repo/src/attestation/$name.h" "$target/"
        done
        if [[ $role == peer ]]; then
            patch --batch --forward --fuzz=0 -p1 < "$repo/patches/phase5/wpa-2.12-cak-ipc.patch"
            cp "$repo/src/attestation/cak_ipc."{c,h} "$target/"
        else
            patch --batch --forward --fuzz=0 -p1 < "$repo/patches/phase5/freeradius-3.2.11-recheck.patch"
            cp "$repo/src/radius/recheck."{c,h} "$target/"
        fi
    fi
    cp "$repo/src/teap/tls13.h" "$target/rlab_teap13.h"
    sed 's/"tls13.h"/"rlab_teap13.h"/' "$repo/src/teap/tls13.c" > "$target/rlab_teap13.c"
fi
if [[ ${RLAB_TEAP_PREPARE_ONLY:-0} == 1 ]]; then exit 0; fi

if [[ $role == peer ]]; then
    cd wpa_supplicant
    cat > .config <<'CONFIG'
CONFIG_DRIVER_WIRED=y
CONFIG_CTRL_IFACE=y
CONFIG_TLS=openssl
CONFIG_EAP_TLS=y
CONFIG_EAP_TLSV1_3=y
CONFIG_EAP_TEAP=y
CONFIG_IEEE8021X_EAPOL=y
CONFIG_EAPOL_TEST=y
CONFIG
    if [[ ${RLAB_TEAP_MACSEC_BUILD:-0} == 1 ]]; then
        printf '%s\n' CONFIG_DRIVER_MACSEC_LINUX=y CONFIG_MACSEC=y CONFIG_LIBNL32=y >> .config
    fi
    if [[ -n $ssl ]]; then
        printf 'CFLAGS += -I%s/include\nLIBS += -L%s/lib -Wl,-rpath,%s/lib\n' "$ssl" "$ssl" "$ssl" >> .config
    fi
    sed -i 's/wpa_debug_show_keys = 1;/wpa_debug_show_keys = 0;/' eapol_test.c
    make -j2 wpa_supplicant eapol_test wpa_cli
    ./wpa_supplicant -v
    ldd ./wpa_supplicant
    sha256sum ./wpa_supplicant ./eapol_test ./wpa_cli
else
    ssl=$(realpath "${ssl:?dedicated OpenSSL prefix required for server}")
    export CPPFLAGS="-I$ssl/include"
    export LDFLAGS="-L$ssl/lib -Wl,-rpath,$ssl/lib -Wl,-rpath,$work/install/lib"
    export PKG_CONFIG_PATH="$ssl/lib/pkgconfig"
    export LD_LIBRARY_PATH="$ssl/lib:$work/install/lib"
    ./configure --prefix="$work/install" --with-openssl-lib-dir="$ssl/lib" \
        --with-openssl-include-dir="$ssl/include" --with-experimental-modules
    make -j2
    make install
    "$work/install/sbin/radiusd" -v
    ldd "$work/install/sbin/radiusd"
    ldd "$work/install/lib/rlm_eap_teap.so"
    sha256sum "$work/install/sbin/radiusd" "$work/install/lib/rlm_eap_teap.so"
fi
