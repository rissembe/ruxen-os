#!/usr/bin/env bash
# Linux : assemble la racine immuable et signe image + manifeste.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
: "${RUXEN_UPDATE_BASE:?Racine minimale complète (sans paquets) préparée par build-image}"
export RUXEN_SIGNING_KEY="${RUXEN_SIGNING_KEY:-$ROOT/build/signing/development.pem}"
[[ -f "$RUXEN_SIGNING_KEY" ]] || { echo 'Clé de signature absente : définir RUXEN_SIGNING_KEY ou préparer build/signing/development.pem.' >&2; exit 1; }
: "${RUXEN_UPDATE_URL:?URL du serveur sans barre finale}"
: "${RUXEN_UPDATE_HIGHLIGHTS:?Fichier UTF-8 des notes commerciales}"
: "${RUXEN_UPDATE_TITLE:?Titre commercial de la version}"
[[ $(uname -s) == Linux ]] || { echo 'Construction Linux requise.' >&2; exit 1; }
for tool in mksquashfs openssl python3 tar; do command -v "$tool" >/dev/null; done
[[ -f "$RUXEN_UPDATE_BASE/init" && -f "$RUXEN_UPDATE_BASE/etc/os-release" ]]
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
mkdir -p "$work/root" build/update
openssl pkey -in "$RUXEN_SIGNING_KEY" -pubout -out "$work/build.pub" 2>/dev/null
openssl pkey -pubin -in "$RUXEN_UPDATE_BASE/etc/ruxen/keys/build.pem" -pubout -out "$work/trust.pub" 2>/dev/null
cmp -s "$work/build.pub" "$work/trust.pub" || { echo 'La clé de signature ne correspond pas à la clé publique des paquets.' >&2; exit 1; }
# Trois jeux couvrent A/B et le remplacement atomique du jeu inactif.
boot_bytes=$(( $(wc -c < "${RUXEN_UPDATE_KERNEL:-images/Image}") + $(wc -c < "${RUXEN_UPDATE_INITRAMFS:-images/initramfs.cpio.gz}") ))
(( 3 * boot_bytes + 16 * 1024 * 1024 <= 512 * 1024 * 1024 * 9 / 10 )) || { echo 'Noyaux et initramfs trop volumineux pour les 512 Mio de démarrage A/B.' >&2; exit 1; }
cp -a "$RUXEN_UPDATE_BASE/." "$work/root/"
rm -rf "$work/root/usr/share/ruxen/packages" "$work/root/data"
mkdir -p "$work/root/data"
rm -f "$work/root/usr/share/ruxen/system.img" "$work/root/usr/share/ruxen/system.img.sig"
# Vérification avec la clé de la racine de construction, jamais celle du paquet.
packages=(runtime applications desktop)
if [[ "${RUXEN_WITH_STUDIO:-0}" == 1 ]]; then
    [[ -s build/desktop/packages/ruxen-studio.rpk && -s build/desktop/packages/ruxen-studio.rpk.sig ]] ||
        { echo 'Studio demandé mais paquet signé manquant.' >&2; exit 1; }
    packages+=(studio)
fi
for name in "${packages[@]}"; do
 package="build/desktop/packages/ruxen-$name.rpk"
 openssl dgst -sha256 -verify "$RUXEN_UPDATE_BASE/etc/ruxen/keys/build.pem" -signature "$package.sig" "$package" >/dev/null
 tar -tzf "$package" | awk 'BEGIN{ok=1} /^\// || /(^|\/)\.\.(\/|$)/ {ok=0} !/^(root(\/|$)|manifest$)/ {ok=0} END{exit !ok}'
 if [[ "$name" == studio ]]; then
     studio_manifest=$(tar --occurrence=1 -xzOf "$package" manifest)
     grep -qx 'format=rpk-1' <<<"$studio_manifest"
     grep -qx 'name=ruxen-studio' <<<"$studio_manifest"
     studio_arch=${RUXEN_ARCH:-$(uname -m)}
     case "$studio_arch" in x86_64) studio_arch=amd64;; aarch64) studio_arch=arm64;; esac
     grep -Fxq "arch=$studio_arch" <<<"$studio_manifest" ||
         { echo 'Architecture du paquet Studio incompatible avec cette image.' >&2; exit 1; }
 fi
 tar -xpzf "$package" -C "$work/root" --strip-components=1 root
 mkdir -p "$work/root/usr/share/ruxen/installed"
 tar --occurrence=1 -xzOf "$package" manifest > "$work/root/usr/share/ruxen/installed/ruxen-$name.manifest"
done
rm -rf "$work/root/data"
mkdir -p "$work/root/data"
# Les valeurs finales de version sont fixées dans la base.
cp "$RUXEN_UPDATE_BASE/etc/os-release" "$work/root/etc/os-release"
version=$(sed -n 's/^VERSION_ID=//p' "$work/root/etc/os-release" | tr -d '"')
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
mkdir -p "$work/root/boot" "$work/root/usr/share/ruxen" "$work/root/usr/bin"
cp "${RUXEN_UPDATE_KERNEL:-images/Image}" "$work/root/boot/Image"
cp "${RUXEN_UPDATE_INITRAMFS:-images/initramfs.cpio.gz}" "$work/root/boot/initramfs.cpio.gz"
cp "$RUXEN_UPDATE_BASE/etc/ruxen/keys/build.pem" "$work/root/usr/share/ruxen/update-key.pem"
# Les scripts de confiance du présent lot priment sur les anciens paquets.
cp initramfs/etc/ruxen-update "$work/root/etc/ruxen-update"
cp initramfs/etc/ruxen-updates "$work/root/usr/bin/ruxen-update"
cp initramfs/etc/ruxen-pkg "$work/root/etc/ruxen-pkg"
cp initramfs/console-login.svc "$work/root/etc/services.d/20-console.svc"
source "$ROOT/scripts/ruxen-build-arch.sh"
ruxen_set_arch "${RUXEN_ARCH:-$(uname -m)}"
ruxen_write_console "$work/root"
image="build/update/ruxen-$version.img"
[[ ! -e "$image" ]] || { echo 'Version déjà construite : changer de version ou archiver la sortie.' >&2; exit 1; }
mksquashfs "$work/root" "$image.tmp" -noappend -comp zstd -all-root -no-progress
mv "$image.tmp" "$image"
openssl dgst -sha256 -sign "$RUXEN_SIGNING_KEY" -out "$image.sig" "$image"
python3 server/manifest.py "$image" --version "$version" \
 --url "${RUXEN_UPDATE_URL%/}/images/ruxen-$version.img" \
 --notes-url "${RUXEN_UPDATE_NOTES_URL:-${RUXEN_UPDATE_URL%/}/notes/$version.html}" \
 --title "$RUXEN_UPDATE_TITLE" --highlights "$RUXEN_UPDATE_HIGHLIGHTS" --output build/update/latest.json
openssl dgst -sha256 -sign "$RUXEN_SIGNING_KEY" -out build/update/latest.json.sig build/update/latest.json
printf 'Image et manifeste signés : %s\n' "$image"
