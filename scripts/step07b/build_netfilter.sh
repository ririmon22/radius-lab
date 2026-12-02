#!/usr/bin/env bash
# Run unprivileged in the Switch guest after offline build dependencies are installed.
set -euo pipefail
umask 077
media=$(realpath "${1:?ISO mount required}")
work=$(realpath -m "${2:?new build directory required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
mkdir -m 700 "$work"
exec > >(tee "$work/build.log") 2>&1
set -x
cd "$media"
sha256sum --strict -c SOURCES.sha256
mkdir "$work"/{inputs,libmnl,libnftnl,nftables,stage}
cp -p "$media"/netfilter/* "$work/inputs"
export DEB_BUILD_OPTIONS=parallel=2
for spec in 'libmnl 1.0.5-2build1' 'libnftnl 1.2.6-2build1' 'nftables 1.0.9-1ubuntu0.1'; do
    read -r name version <<< "$spec"
    cd "$work/$name"
    dpkg-source -x "$work/inputs/${name}_$version.dsc" src
    cd src
    dpkg-buildpackage -b -us -uc
    cd ..
    sha256sum ./*.deb
    for deb in ./*.deb; do
        case $deb in *-dbgsym*) continue ;; esac
        dpkg-deb -x "$deb" "$work/stage"
    done
done
stage="$work/stage"
export LD_LIBRARY_PATH="$stage/usr/lib/x86_64-linux-gnu"
"$stage/usr/sbin/nft" --version
sha256sum "$stage/usr/sbin/nft" "$LD_LIBRARY_PATH/libmnl.so.0" \
    "$LD_LIBRARY_PATH/libnftnl.so.11" "$LD_LIBRARY_PATH/libnftables.so.1"
ldd "$stage/usr/sbin/nft"
