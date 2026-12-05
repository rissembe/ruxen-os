#!/usr/bin/env bash
# Reconstruit tout Ruxen OS depuis le Mac (Docker Desktop doit tourner) : image disque + initramfs.
# Le noyau (images/Image) doit déjà exister (scripts/build-kernel.sh, long : une seule fois).
# Mots de passe (optionnel) : RUXEN_PASSWORD=... RUXEN_ROOT_PASSWORD=... scripts/rebuild-all.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
source "$ROOT/scripts/ruxen-build-arch.sh"
ruxen_set_arch "${RUXEN_ARCH:-arm64}"
test -f images/Image || { echo "images/Image manquant : lancer scripts/build-kernel.sh" >&2; exit 1; }
docker info >/dev/null 2>&1 || { echo "Docker ne répond pas : lancer Docker Desktop" >&2; exit 1; }
export RUXEN_SIGNING_KEY="${RUXEN_SIGNING_KEY:-$ROOT/build/signing/development.pem}"
[[ -f "$RUXEN_SIGNING_KEY" ]] || { echo 'Clé de signature absente : définir RUXEN_SIGNING_KEY ou préparer build/signing/development.pem.' >&2; exit 1; }
: "${RUXEN_UPDATE_URL:?Définir l’URL du serveur de mises à jour}"
: "${RUXEN_UPDATE_TITLE:?Définir le titre commercial}"
: "${RUXEN_UPDATE_HIGHLIGHTS:?Définir le fichier des notes commerciales}"
[[ -f "$RUXEN_UPDATE_HIGHLIGHTS" ]] || { echo 'Fichier de notes introuvable.' >&2; exit 1; }
RUXEN_SIGNING_KEY="$(cd "$(dirname "$RUXEN_SIGNING_KEY")" && pwd)/$(basename "$RUXEN_SIGNING_KEY")"
RUXEN_UPDATE_HIGHLIGHTS="$(cd "$(dirname "$RUXEN_UPDATE_HIGHLIGHTS")" && pwd)/$(basename "$RUXEN_UPDATE_HIGHLIGHTS")"
if [[ "${RUXEN_REUSE_PACKAGES:-0}" != 1 ]]; then "$ROOT/scripts/build-desktop.sh"; fi
# La clé reste un fichier local monté en lecture seule, jamais copié dans une racine.
docker run --rm --platform "$RUXEN_PLATFORM" -e RUXEN_ARCH -e RUXEN_PASSWORD -e RUXEN_ROOT_PASSWORD \
    -e RUXEN_SIGNING_KEY=/run/ruxen-signing.pem \
    -e RUXEN_UPDATE_URL -e RUXEN_UPDATE_TITLE -e RUXEN_UPDATE_HIGHLIGHTS=/run/ruxen-notes.txt -e RUXEN_UPDATE_NOTES_URL -e RUXEN_VERSION_ID -e RUXEN_UPDATE_ONLY \
    -e RUXEN_X86_HP_HARDWARE -e RUXEN_WITH_STUDIO \
    -v "$RUXEN_SIGNING_KEY:/run/ruxen-signing.pem:ro" \
    -v "$RUXEN_UPDATE_HIGHLIGHTS:/run/ruxen-notes.txt:ro" \
    -v "$ROOT:/work" -w /work ubuntu:22.04 bash -lc '
    apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq \
        gdisk mtools e2fsprogs dosfstools "grub-efi-$RUXEN_ARCH-bin" gcc libc6-dev busybox-static binutils cpio gzip squashfs-tools cryptsetup-bin jq util-linux openssl python3 >/dev/null &&
    scripts/build-image.sh'
if [[ "${RUXEN_UPDATE_ONLY:-0}" == 1 ]]; then
    echo 'OK : image de mise à jour signée dans build/update ; live existant conservé.'
    exit 0
fi
echo "OK : images/os.img et images/initramfs.cpio.gz à jour."
echo "Tester : scripts/test-boot.sh   |   Fenêtre graphique : RUXEN_GUI=1 scripts/run-qemu-disk.sh"
