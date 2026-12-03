#!/usr/bin/env bash
# Dedicated Switch VM. Build the signed, pinned STEP 07-B input with a local patch.
set -euo pipefail
umask 077
media=$(realpath "${1:?read-only media required}")
work=$(realpath -m "${2:?new build path required}")
ssl=$(realpath "${3:?private OpenSSL prefix required}")
case ",$(findmnt -n -o OPTIONS --target "$media")," in *,ro,*) ;; *) exit 2 ;; esac
(cd "$media" && sha256sum --strict -c SOURCES.sha256 >/dev/null)
printf "%s  %s\n" 994bfae6b4277401eb34a605c8183505408ee85eda4d9648366a4300aa04931c "$media/hostapd-2.12.1.tar.gz" | sha256sum --strict -c
mkdir -m 700 "$work"
tar -xf "$media/hostapd-2.12.1.tar.gz" -C "$work"
cd "$work/hostapd-2.12.1"
patch --fuzz=0 --batch -p1 < "$media/hostapd-2.12.1-radius-admission.patch"
cd hostapd
cp "$media/hostapd.config" .config
printf 'CFLAGS += -I%s/include\nLIBS += -L%s/lib -Wl,-rpath,%s/lib\n' "$ssl" "$ssl" "$ssl" >> .config
make -j2 hostapd
sha256sum hostapd
