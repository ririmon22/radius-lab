#!/usr/bin/env bash
# Build the signed stable source and bounded PoC patch on the RADIUS guest.
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only ISO mount required}")
work=$(realpath -m "${2:?new build directory required}")
ssl=$(realpath "${3:?dedicated OpenSSL prefix required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
"$ssl/bin/openssl" version | grep -E '^OpenSSL 3\.5\.10 '
mkdir -m 700 "$work"
exec > >(tee "$work/build.log") 2>&1
cd "$media"
sha256sum --strict -c SOURCES.sha256
printf '%s  %s\n' 6cc6be535ca33ad13080b7d4114b75f810a946f11ae0788f54557a271066b114 freeradius-server-3.2.11.tar.gz | sha256sum --strict -c
gpgv --keyring "$media/freeradius-release.gpg" freeradius-server-3.2.11.tar.gz.sig freeradius-server-3.2.11.tar.gz
cd "$work"
tar -xzf "$media/freeradius-server-3.2.11.tar.gz"
cd freeradius-server-3.2.11
patch --batch --forward --fuzz=0 -p1 < "$media/freeradius-3.2.11-ocsp-staple.patch"
patch --batch --forward --fuzz=0 -p1 < "$media/freeradius-3.2.11-protected-success.patch"
export CPPFLAGS="-I$ssl/include"
export LDFLAGS="-L$ssl/lib -Wl,-rpath,$ssl/lib -Wl,-rpath,$work/install/lib"
export PKG_CONFIG_PATH="$ssl/lib/pkgconfig"
export LD_LIBRARY_PATH="$ssl/lib:$work/install/lib"
./configure --prefix="$work/install" --with-openssl-lib-dir="$ssl/lib" \
    --with-openssl-include-dir="$ssl/include" --without-experimental-modules
make -j2
make install
server="$work/install/sbin/radiusd"
"$server" -v
sha256sum "$server" "$work/install/lib/rlm_eap_tls.so"
ldd "$server"
ldd "$work/install/lib/rlm_eap_tls.so"
