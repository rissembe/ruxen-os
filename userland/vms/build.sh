#!/usr/bin/env bash
# Construit le paquet Boutique optionnel « Machines virtuelles » (QEMU aarch64 +
# x86_64 + firmwares UEFI AAVMF/OVMF + qemu-img) au format RPK v1.
#
# Sorties :
#   build/vms/ruxen-vms.rpk
#   build/vms/ruxen-vms.manifest
#   build/vms/ruxen-vms.rpk.sha256
#   build/vms/ruxen-vms.rpk.sig  (si build/signing/development.pem existe)
#
# Compatible avec l'extraction dans /data/apps/rpk (racine squashfs) ou / grâce
# aux enveloppes résolvant leurs bibliothèques et ROM relativement à leur chemin.
#
# Prérequis : Docker Desktop lancé (linux/arm64), au moins 4 Go libres.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/vms"
mkdir -p "$OUT"

if ! command -v docker >/dev/null 2>&1; then
  echo "Erreur : Docker est requis pour assembler ruxen-vms.rpk." >&2
  exit 1
fi

echo "== Construction de build/vms/ruxen-vms.rpk (aarch64, Debian bookworm) =="

docker run --rm --platform linux/arm64 \
  -v "$OUT:/out" \
  debian:bookworm bash -euo pipefail -c '
export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
  qemu-system-arm qemu-system-x86 qemu-utils \
  qemu-efi-aarch64 ovmf ipxe-qemu seabios \
  python3 ca-certificates
rm -rf /var/lib/apt/lists/*

STAGE=/tmp/rpk-root
LIBDIR="$STAGE/usr/lib/ruxen-vms"
BINDIR="$LIBDIR/bin"
mkdir -p "$STAGE/usr/bin" "$BINDIR" "$LIBDIR" "$STAGE/usr/share"

# Copier les exécutables QEMU nécessaires uniquement
for b in qemu-system-aarch64 qemu-system-x86_64 qemu-img; do
  src="$(command -v "$b")"
  cp -L "$src" "$BINDIR/$b"
  chmod 755 "$BINDIR/$b"
done

# Collecter les bibliothèques partagées requises par ces trois binaires
# (hors glibc de base déjà présente dans Ruxen)
collect_libs() {
  ldd "$1" 2>/dev/null | awk "/=> \// {print \$3}" | while read -r lib; do
    base="$(basename "$lib")"
    case "$base" in
      libc.so.*|libm.so.*|libpthread.so.*|libdl.so.*|librt.so.*|ld-linux-*.so.*)
        continue ;;
    esac
    [ -e "$LIBDIR/$base" ] || cp -L "$lib" "$LIBDIR/$base"
  done
}
for b in qemu-system-aarch64 qemu-system-x86_64 qemu-img; do
  collect_libs "$BINDIR/$b"
done

# Copier les firmwares UEFI (aarch64 + x86_64) et les ROM QEMU utiles
for d in /usr/share/AAVMF /usr/share/qemu-efi-aarch64 /usr/share/OVMF /usr/share/seabios /usr/share/qemu; do
  if [ -d "$d" ]; then
    cp -a "$d" "$STAGE/usr/share/"
  fi
done
# Alléger : retirer les firmwares d’architectures non gérées (sparc, ppc, s390, riscv…)
rm -f "$STAGE/usr/share/qemu/"*sparc* "$STAGE/usr/share/qemu/"*ppc* \
      "$STAGE/usr/share/qemu/"*s390* "$STAGE/usr/share/qemu/"*openbios* \
      "$STAGE/usr/share/qemu/"*opensbi* "$STAGE/usr/share/qemu/"*skiboot* \
      "$STAGE/usr/share/qemu/"*palcode* "$STAGE/usr/share/qemu/"*hppa* 2>/dev/null || true

# Enveloppes relocalisables (/usr/bin ou /data/apps/rpk/usr/bin)
for b in qemu-system-aarch64 qemu-system-x86_64; do
  cat > "$STAGE/usr/bin/$b" <<EOF
#!/bin/sh
BASE="\$(cd "\$(dirname "\$0")/.." && pwd)"
export LD_LIBRARY_PATH="\$BASE/lib/ruxen-vms\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}"
exec "\$BASE/lib/ruxen-vms/bin/$b" -L "\$BASE/share/qemu" "\$@"
EOF
  chmod 755 "$STAGE/usr/bin/$b"
done

cat > "$STAGE/usr/bin/qemu-img" <<'"'"'EOF'"'"'
#!/bin/sh
BASE="$(cd "$(dirname "$0")/.." && pwd)"
export LD_LIBRARY_PATH="$BASE/lib/ruxen-vms${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$BASE/lib/ruxen-vms/bin/qemu-img" "$@"
EOF
chmod 755 "$STAGE/usr/bin/qemu-img"

# Empaquetage RPK v1 : manifest en premier membre de l’archive
python3 - <<'"'"'PY'"'"'
from pathlib import Path
import tarfile

stage = Path("/tmp/rpk-root")
out = Path("/out")
seen = {(p.stat().st_dev, p.stat().st_ino): p.stat().st_size
        for p in stage.rglob("*") if p.is_file() and not p.is_symlink()}
kib = sum(seen.values()) // 1024
manifest = out / "ruxen-vms.manifest"
manifest.write_text(
    "format=rpk-1\n"
    "name=ruxen-vms\n"
    "version=0.3.0\n"
    "arch=aarch64\n"
    f"installed_kib={kib}\n"
    "description=Moteur de machines virtuelles (QEMU aarch64/x86_64 et firmwares UEFI)\n"
)
rpk = out / "ruxen-vms.rpk"
with tarfile.open(rpk, "w:gz", compresslevel=6) as tf:
    tf.add(manifest, arcname="manifest", recursive=False)
    tf.add(stage, arcname="root")
rpk_mb = rpk.stat().st_size / (1024 * 1024)
inst_mb = kib / 1024
print(f"Paquet construit : {rpk.name} ({rpk_mb:.1f} Mo compressé, {inst_mb:.1f} Mo installé)")
PY
'

# Somme SHA-256 et signature optionnelle avec la clé de développement locale
(cd "$OUT" && shasum -a 256 ruxen-vms.rpk > ruxen-vms.rpk.sha256)

KEY="$ROOT/build/signing/development.pem"
if [ -f "$KEY" ]; then
  openssl dgst -sha256 -sign "$KEY" -out "$OUT/ruxen-vms.rpk.sig" "$OUT/ruxen-vms.rpk"
  echo "Signature générée : $OUT/ruxen-vms.rpk.sig"
else
  echo "Note : clé $KEY absente — signature .sig à générer lors de l’intégration."
fi
