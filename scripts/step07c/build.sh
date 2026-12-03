#!/usr/bin/env bash
# Run unprivileged on the dedicated Jammy RADIUS guest.
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only ISO mount required}")
work=$(realpath -m "${2:?new build directory required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
mkdir -m 700 "$work"
exec > >(tee "$work/build.log") 2>&1
set -x
cd "$media"
sha256sum --strict -c SOURCES.sha256
cd "$work"
ssl="$work/openssl"
tar -xzf "$media/openssl-3.5.10.tar.gz"
cd openssl-3.5.10
./Configure linux-x86_64 shared no-tests --prefix="$ssl" --openssldir="$ssl/ssl" \
    --libdir=lib "-Wl,-rpath,$ssl/lib"
make -j2 build_sw
make install_sw
install -d "$ssl/ssl"
install -m 600 apps/openssl.cnf "$ssl/ssl/openssl.cnf"
"$ssl/bin/openssl" version
cd "$work"
tar -xzf "$media/freeradius-server-4.0~alpha1.tar.gz"
cd freeradius-server-4.0~alpha1
export CPPFLAGS="-I$ssl/include"
export LDFLAGS="-L$ssl/lib -Wl,-rpath,$ssl/lib -Wl,-rpath,$work/radius/lib"
export PKG_CONFIG_PATH="$ssl/lib/pkgconfig"
export LD_LIBRARY_PATH="$ssl/lib:$work/radius/lib"
./configure --prefix="$work/radius" --with-openssl-lib-dir="$ssl/lib" \
    --with-openssl-include-dir="$ssl/include" --without-experimental-modules
make -j2
make install
server="$work/radius/sbin/radiusd"
"$server" -v
sha256sum "$server"
ldd "$server"
