#!/usr/bin/env bash
# Démarre images/os.img avec le firmware UEFI aarch64 de QEMU.
# Modes d'affichage (variable RUXEN_GUI) :
#   0 (défaut)  console série dans le terminal, pas de fenêtre
#   1           fenêtre graphique (écran de démarrage Ruxen) + console série dans le terminal
#   headless    écran virtuel sans fenêtre ; capture : echo "screendump /tmp/ecran.ppm" | nc -U $RUXEN_MON
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FIRMWARE="${RUXEN_FIRMWARE:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
DISK_ARGS=()
# Les tests écrivent dans un overlay temporaire QEMU, supprimé à l'arrêt.
if [[ "${RUXEN_SNAPSHOT:-0}" == 1 ]]; then
    DISK_ARGS=(-snapshot)
fi
VARS="$(mktemp "${TMPDIR:-/tmp}/ruxen-vars.XXXXXX")"
trap 'rm -f "$VARS"' EXIT
truncate -s 64M "$VARS"
case "${RUXEN_GUI:-0}" in
    1)        DISPLAY_ARGS=(-device ramfb -device qemu-xhci,id=xhci -device usb-kbd,bus=xhci.0 -display cocoa -serial mon:stdio) ;;
    headless) DISPLAY_ARGS=(-device ramfb -device qemu-xhci,id=xhci -device usb-kbd,bus=xhci.0 -display none -serial stdio -monitor "unix:${RUXEN_MON:-/tmp/ruxen-mon.sock},server,nowait") ;;
    *)        DISPLAY_ARGS=(-nographic) ;;
esac
qemu-system-aarch64 -machine virt,accel=hvf -cpu host -m 1G "${DISPLAY_ARGS[@]}" ${DISK_ARGS[@]+"${DISK_ARGS[@]}"} \
    -drive "if=pflash,format=raw,readonly=on,file=$FIRMWARE" \
    -drive "if=pflash,format=raw,file=$VARS" \
    -drive "if=none,id=os,format=raw,file=$ROOT/images/os.img" \
    -device virtio-blk-pci,drive=os \
    -netdev user,id=net0 -device virtio-net-pci,netdev=net0
