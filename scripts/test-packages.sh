#!/usr/bin/env bash
# Verify the actual artifacts and prove that a modified package is rejected.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
P="$ROOT/build/desktop"
for archive in "$P/packages/"*.rpk; do
    openssl dgst -sha256 -verify "$P/development.pub" -signature "$archive.sig" "$archive" >/dev/null
    printf 'OK : signature %s\n' "${archive##*/}"
done
TEST="$(mktemp "${TMPDIR:-/tmp}/ruxen-rpk-tampered.XXXXXX")"
trap 'rm -f "$TEST"' EXIT
cp "$P/packages/ruxen-desktop.rpk" "$TEST"
printf '\npaquet altéré\n' >> "$TEST"
if openssl dgst -sha256 -verify "$P/development.pub" -signature "$P/packages/ruxen-desktop.rpk.sig" "$TEST" >/dev/null 2>&1; then
    echo 'ÉCHEC : paquet modifié accepté' >&2;exit 1
fi
echo 'OK : paquet modifié refusé'
