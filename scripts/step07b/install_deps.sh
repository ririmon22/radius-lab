#!/usr/bin/env bash
# Run as root on a dedicated guest with only the lab interfaces attached.
set -euo pipefail
media=$(realpath "${1:?ISO mount required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
cd "$media"
sha256sum --strict -c SOURCES.sha256
if [[ -d debs ]]; then
    selected=()
    for archive in "$media"/debs/*.deb; do
        name=$(dpkg-deb -f "$archive" Package)
        version=$(dpkg-deb -f "$archive" Version)
        case "$name" in openssl|libssl*) exit 2 ;; esac
        installed=$(dpkg-query -W -f='${Version}' "$name" 2>/dev/null) || installed=
        if [[ -z $installed ]] || dpkg --compare-versions "$installed" lt "$version"; then
            selected+=("$archive")
        fi
    done
    if (( ${#selected[@]} )); then
        apt-get -o Dir::Etc::sourcelist=/dev/null -o Dir::Etc::sourceparts=- \
            --no-remove --no-install-recommends -y install "${selected[@]}"
    fi
elif [[ -d BaseOS && -d AppStream ]]; then
    if [[ -n $(find BaseOS AppStream -name 'openssl-*.rpm' -print -quit) ]]; then exit 2; fi
    find BaseOS AppStream -name '*.rpm' -exec rpmkeys --checksig {} +
    dnf --disablerepo='*' --repofrompath="labbase,file://$media/BaseOS" \
        --repofrompath="labapp,file://$media/AppStream" --setopt=labbase.gpgcheck=1 \
        --setopt=labapp.gpgcheck=1 --setopt=install_weak_deps=False \
        -y install gcc make perl-interpreter perl-IPC-Cmd perl-Test-Harness perl-Test-Simple \
        perl-JSON-PP perl-Time-Piece
else
    exit 2
fi
