#!/usr/bin/env bash
# Run inside a dedicated guest. The first argument is the read-only ISO mount.
set -euo pipefail
umask 077
media=$(realpath "${1:?ISO mount required}")
work=$(realpath -m "${2:?new build directory required}")
role=${3:?switch or supplicant required}
case $role in switch|supplicant) ;; *) exit 2 ;; esac
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
mkdir -m 700 "$work"
exec > >(tee "$work/build.log") 2>&1
set -x
cd "$media"
sha256sum --strict -c SOURCES.sha256
cd "$work"
prefix="$work/openssl"
tar -xzf "$media/openssl-3.5.10.tar.gz"
cd openssl-3.5.10
./Configure linux-x86_64 shared --prefix="$prefix" --openssldir="$prefix/ssl" \
    --libdir=lib "-Wl,-rpath,$prefix/lib"
make -j2
make test TESTS='test_sslapi test_ssl_new'
make install_sw
install -d "$prefix/ssl"
install -m 600 apps/openssl.cnf "$prefix/ssl/openssl.cnf"
"$prefix/bin/openssl" version -a
"$prefix/bin/openssl" list -providers
"$prefix/bin/openssl" ciphers -s -tls1_3 -ciphersuites TLS_AES_128_GCM_SHA256
cd "$work"
case $role in
    switch) component=hostapd; version=2.12.1 ;;
    supplicant) component=wpa_supplicant; version=2.12 ;;
esac
tar -xzf "$media/$component-$version.tar.gz"
cd "$component-$version/$component"
cp "$media/$component.config" .config
printf '\nCFLAGS += -I%s/include\nLIBS += -L%s/lib -Wl,-rpath,%s/lib\n' \
    "$prefix" "$prefix" "$prefix" >> .config
make -j2 "$component"
"./$component" -v || test "$?" -eq 1
sha256sum "./$component" "$prefix/bin/openssl" "$prefix/lib/libssl.so.3" "$prefix/lib/libcrypto.so.3"
ldd "./$component"
ldd "$prefix/bin/openssl"
