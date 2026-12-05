#!/usr/bin/env bash
# Live protégé + cible de test persistante, exclusivement un fichier du projet.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TARGET="$ROOT/build/installer-target.img"
FIRMWARE="${RUXEN_FIRMWARE:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
MODE="${1:-live}"
[[ "$#" -le 1 && ( "$MODE" == live || "$MODE" == --installed ) ]] || { echo 'Usage : scripts/run-installer.sh [--installed]' >&2; exit 1; }
for tool in qemu-system-aarch64 truncate; do
    command -v "$tool" >/dev/null || { echo "Outil manquant : $tool" >&2; exit 1; }
done
[[ -f "$ROOT/images/os.img" && -f "$FIRMWARE" ]] || { echo 'Image live ou firmware absent' >&2; exit 1; }
mkdir -p "$ROOT/build"
TEST_TARGET=
TEST_SPARE=
EXTRA_DRIVES=()
if [[ "${RUXEN_INSTALL_TEST:-0}" == 1 ]]; then
    [[ "$MODE" == live ]] || { echo 'Mode test réservé au live' >&2; exit 1; }
    TEST_TARGET="$(mktemp "$ROOT/build/installer-test.XXXXXX")"
    TARGET="$TEST_TARGET"
    truncate -s 20G "$TARGET"
    TEST_SPARE="$(mktemp "$ROOT/build/installer-spare.XXXXXX")"
    truncate -s 20G "$TEST_SPARE"
    EXTRA_DRIVES=(-drive "if=none,id=spare,format=raw,file=$TEST_SPARE" -device virtio-blk-pci,drive=spare)
fi
[[ ! -L "$TARGET" ]] || { echo 'La cible ne doit pas être un lien symbolique' >&2; exit 1; }
if [[ ! -e "$TARGET" ]]; then
    [[ "$MODE" != --installed ]] || { echo 'Installer le système avant de démarrer la cible' >&2; exit 1; }
    (set -o noclobber; : > "$TARGET")
    truncate -s 20G "$TARGET"
fi
[[ -f "$TARGET" ]] || { echo 'La cible doit être un fichier image ordinaire' >&2; exit 1; }
# Ne pas agrandir silencieusement une ancienne installation persistante.
if [[ $(uname -s) == Darwin ]]; then target_bytes=$(stat -f %z "$TARGET"); else target_bytes=$(stat -c %s "$TARGET"); fi
(( target_bytes >= 20 * 1024 * 1024 * 1024 )) || { echo 'Ancienne cible inférieure à 20 Gio : archiver build/installer-target.img puis relancer pour créer une cible neuve.' >&2; exit 1; }
VARS="$(mktemp "${TMPDIR:-/tmp}/ruxen-install-vars.XXXXXX")"
trap 'rm -f "$VARS"; [[ -z "$TEST_TARGET" ]] || rm -f "$TEST_TARGET"; [[ -z "$TEST_SPARE" ]] || rm -f "$TEST_SPARE"' EXIT
truncate -s 64M "$VARS"
DISPLAY_ARGS=(-display cocoa -serial mon:stdio)
QMP_ARGS=()
if [[ -n "${RUXEN_QMP:-}" ]]; then QMP_ARGS=(-qmp "unix:$RUXEN_QMP,server=on,wait=off"); fi
if [[ "${RUXEN_GUI:-1}" == headless ]]; then
    DISPLAY_ARGS=(-display none -serial stdio -monitor "unix:${RUXEN_MON:-/tmp/ruxen-installer-mon.sock},server,nowait")
fi
printf 'Live protégé : %s\nCible de test : %s (vdb)\n' "$ROOT/images/os.img" "$TARGET"
if [[ -n "$TEST_SPARE" ]]; then printf 'Seconde cible de test : %s (vdc)\n' "$TEST_SPARE"; fi
DRIVES=()
if [[ "$MODE" == live ]]; then
    DRIVES=(-drive "if=none,id=live,format=raw,snapshot=on,file=$ROOT/images/os.img" -device virtio-blk-pci,drive=live)
else
    echo 'Démarrage de la cible seule (vda), connexion sur la console série.'
fi
qemu-system-aarch64 -machine virt,accel=hvf -cpu host -smp 2 -m 2G \
    -device ramfb -device qemu-xhci,id=xhci -device usb-kbd,bus=xhci.0 -device usb-tablet,bus=xhci.0 "${DISPLAY_ARGS[@]}" ${QMP_ARGS[@]+"${QMP_ARGS[@]}"} \
    -drive "if=pflash,format=raw,readonly=on,file=$FIRMWARE" \
    -drive "if=pflash,format=raw,file=$VARS" \
    ${DRIVES[@]+"${DRIVES[@]}"} \
    -drive "if=none,id=target,format=raw,file=$TARGET" -device virtio-blk-pci,drive=target \
    ${EXTRA_DRIVES[@]+"${EXTRA_DRIVES[@]}"} \
    -netdev user,id=net0 -device virtio-net-pci,netdev=net0
