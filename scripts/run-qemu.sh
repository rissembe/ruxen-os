#!/usr/bin/env bash
# Lance l'OS sous QEMU (aarch64). À exécuter sur le Mac : brew install qemu
# Usage : scripts/run-qemu.sh [chemin/vers/Image]
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${1:-$ROOT/images/Image}"
exec qemu-system-aarch64 -machine virt,accel=hvf -cpu host -m 1G -nographic \
  -netdev user,id=net0 -device virtio-net-pci,netdev=net0 \
  -kernel "$KERNEL" -initrd "$ROOT/images/initramfs.cpio.gz" \
  -append "console=ttyAMA0 rdinit=/init quiet"
