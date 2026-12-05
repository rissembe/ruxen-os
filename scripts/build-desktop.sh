#!/usr/bin/env bash
# Debian is a temporary build workshop, not the installed package manager.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/scripts/ruxen-build-arch.sh"
ruxen_set_arch "${RUXEN_ARCH:-arm64}"
mkdir -p "$ROOT/build/desktop" "$ROOT/build/signing"
KEY="${RUXEN_SIGNING_KEY:-$ROOT/build/signing/development.pem}"
if [[ ! -f "$KEY" ]]; then (umask 077; openssl genrsa -out "$KEY" 3072); fi
# La clé passe en secret de construction : elle n'entre dans aucune couche d'image.
docker build --platform "$RUXEN_PLATFORM" -f "$ROOT/userland/desktop/Dockerfile" \
    --secret id=ruxen_signing,src="$KEY" \
    --output "type=local,dest=$ROOT/build/desktop" "$ROOT"
openssl rsa -in "$KEY" -pubout -out "$ROOT/build/desktop/development.pub" 2>/dev/null
for package in "$ROOT/build/desktop/packages/"*.rpk; do
    openssl dgst -sha256 -sign "$KEY" -out "$package.sig" "$package"
done
printf '%s\n' "$RUXEN_ARCH" > "$ROOT/build/desktop/architecture"
echo 'OK : paquets Ruxen .rpk signés + inventaire des composants tiers'
