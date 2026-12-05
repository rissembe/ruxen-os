#!/bin/sh
# À exécuter comme root dans une étape Docker Debian bookworm pour la cible.
set -eu
sortie=${1:-/out}
travail=$(mktemp -d)
trap 'rm -rf "$travail"' EXIT HUP INT TERM
mkdir -p "$sortie"
command -v debootstrap >/dev/null
command -v zstd >/dev/null
arch=$(dpkg --print-architecture)
case "$arch" in arm64|amd64) :;; *) echo "Architecture non prise en charge : $arch" >&2; exit 2;; esac
debootstrap --arch="$arch" --variant=minbase --include=ca-certificates,sudo,locales,fakeroot bookworm "$travail/racine" https://deb.debian.org/debian
printf '#!/bin/sh\nexit 101\n' > "$travail/racine/usr/sbin/policy-rc.d"
chmod 755 "$travail/racine/usr/sbin/policy-rc.d"
printf 'fr_FR.UTF-8 UTF-8\n' > "$travail/racine/etc/locale.gen"
chroot "$travail/racine" locale-gen
printf 'LANG=fr_FR.UTF-8\n' > "$travail/racine/etc/default/locale"
printf 'deb https://deb.debian.org/debian bookworm main\ndeb https://security.debian.org/debian-security bookworm-security main\ndeb https://deb.debian.org/debian bookworm-updates main\n' > "$travail/racine/etc/apt/sources.list"
mkdir -p "$travail/racine/var/lib/ruxen"
chroot "$travail/racine" apt-get clean
rm -rf "$travail/racine/var/lib/apt/lists/"* "$travail/racine/usr/share/doc/"* "$travail/racine/usr/share/man/"*
tar --numeric-owner -C "$travail/racine" -cf "$travail/debian.tar" .
zstd -T0 -19 "$travail/debian.tar" -o "$sortie/debian-bookworm-$arch.tar.zst"
wc -c "$sortie/debian-bookworm-$arch.tar.zst"
sha256sum "$sortie/debian-bookworm-$arch.tar.zst" > "$sortie/debian-bookworm-$arch.tar.zst.sha256"
