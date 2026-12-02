#!/usr/bin/env bash
# Host-side, read-only APT acquisition using a dedicated cache and guest status.
set -euo pipefail
umask 077
root=$(realpath -m "${1:?dedicated directory required}")
status=$(realpath "${2:?guest dpkg status snapshot required}")
shift 2
case ${1:-} in update|source|download|install|build-dep) ;; *) exit 2 ;; esac
operation=$1
shift
repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)
case "$root" in "$repo_root/.radius-lab-local/"*) ;; *) exit 2 ;; esac
mkdir -p "$root"/{lists/partial,archives/partial}
if [[ ! -f $root/apt-isolation.conf ]]; then
    (set -o noclobber; printf '%s\n' 'Dir::Etc::parts "/dev/null";' 'Dir::Etc::main "/dev/null";' \
        > "$root/apt-isolation.conf")
fi
export APT_CONFIG="$root/apt-isolation.conf"
if [[ ! -f $root/sources.list ]]; then
    (
        set -o noclobber
        for entry in 'archive.ubuntu.com noble' 'archive.ubuntu.com noble-updates' 'security.ubuntu.com noble-security'; do
            read -r site suite <<< "$entry"
            for type in deb deb-src; do
                printf '%s [arch=amd64 signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] https://%s/ubuntu %s main universe\n' \
                    "$type" "$site" "$suite"
            done
        done > "$root/sources.list"
    )
fi
apt_options=(
    -o "Dir::Etc::sourcelist=$root/sources.list" -o Dir::Etc::sourceparts=-
    -o "Dir::State::lists=$root/lists" -o "Dir::State::status=$status"
    -o "Dir::Cache::archives=$root/archives" -o Dir::Cache::pkgcache=
    -o Dir::Cache::srcpkgcache= -o APT::Architecture=amd64
    -o "APT::Sandbox::User=$(id -un)" -o Acquire::Languages=none
)
case "$operation" in
    update) apt-get "${apt_options[@]}" update ;;
    install|build-dep)
        apt-get "${apt_options[@]}" --download-only --no-remove --no-install-recommends -y "$operation" -- "$@"
        ;;
    source|download)
        mkdir -p "$root/inputs"
        cd "$root/inputs"
        apt-get "${apt_options[@]}" --download-only "$operation" -- "$@"
        ;;
esac
