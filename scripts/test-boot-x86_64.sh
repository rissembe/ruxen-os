#!/usr/bin/env bash
# Vérifie le support live Ruxen x86-64 sur SATA virtuel QEMU, jamais un disque physique.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
image="$ROOT/images/os.img"
[[ -f "$image" && ! -L "$image" ]] || { echo 'Image live régulière absente.' >&2; exit 2; }
case "$image" in *,*) echo 'Chemin d’image contenant une virgule : refus.' >&2; exit 2;; esac
for cmd in mdir qemu-system-x86_64; do command -v "$cmd" >/dev/null || { echo "Outil absent : $cmd" >&2; exit 2; }; done
mdir -i "$image@@1048576" ::/EFI/BOOT/BOOTX64.EFI >/dev/null || { echo 'Pas de chargeur BOOTX64.EFI dans l’ESP.' >&2; exit 2; }
fw=${RUXEN_X86_OVMF_DIR:-/opt/homebrew/share/qemu}

[[ -r "$fw/edk2-x86_64-code.fd" && -r "$fw/edk2-i386-vars.fd" ]] || { echo 'Firmware OVMF x86-64 absent.' >&2; exit 2; }
out=$(mktemp -d /tmp/rxp.XXXXXX)
cp "$fw/edk2-i386-vars.fd" "$out/vars.fd"
log="$ROOT/build/x86-live-serial.log"
mkdir -p "$ROOT/build"
log=$(mktemp "$log.XXXXXX")
pid=
cleanup() {
    if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
    rm -f "$out/vars.fd"
    rmdir "$out" 2>/dev/null || true
}
trap cleanup EXIT
qemu-system-x86_64 -machine q35,accel=tcg -cpu max -smp 2 -m 2560 \
    -display none -monitor none -serial "file:$log" -nic none \
    -drive "if=pflash,format=raw,readonly=on,file=$fw/edk2-x86_64-code.fd" \
    -drive "if=pflash,format=raw,file=$out/vars.fd" \
    -drive "if=none,id=live,format=raw,snapshot=on,file=$image" \
    -device ide-hd,drive=live,bus=ide.0,bootindex=1 &
pid=$!
for ((i=0;i<240;i++)); do
    if grep -Fq '=== Ruxen OS' "$log"; then
        printf 'OK : GRUB UEFI x86-64 a démarré Linux et init Ruxen depuis SATA virtuel.\n%s\n' "$log"
        exit 0
    fi
    if ! kill -0 "$pid" 2>/dev/null; then break; fi
    sleep 1
done
printf 'Bannière Ruxen non observée ; journal série : %s\n' "$log" >&2
exit 1
