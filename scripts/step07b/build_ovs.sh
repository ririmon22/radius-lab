#!/usr/bin/env bash
# User-space build from the verified release tag. Does not load a datapath.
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
cd "$work"
tar -xzf "$media/ovs-3.7.1.tar.gz"
cd ovs-3.7.1
./boot.sh
# OVSDB/OpenFlow acceptance uses local UNIX sockets.
./configure --prefix="$work/install" --without-dpdk --disable-ssl
make -j2
make install
for command in ovsdb-server ovsdb-client ovs-vswitchd ovs-ofctl; do
    binary=$(find "$work/install/bin" "$work/install/sbin" -name "$command" -type f -print -quit)
    "$binary" --version
    sha256sum "$binary"
    ldd "$binary"
done
