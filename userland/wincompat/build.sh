#!/bin/sh
# À lancer dans Docker Linux aarch64. Aucun téléchargement implicite.
set -eu
cd "$(dirname "$0")/../.."
[ "$(uname -s)" = Linux ] && [ "$(uname -m)" = aarch64 ] || { echo 'Construction requise sous Linux aarch64.' >&2; exit 1; }
: "${WINCOMPAT_STAGE:?Dossier absolu contenant les moteurs préparés et leurs licences}"
: "${RUXEN_SIGNING_KEY:?Clé privée de construction, hors dépôt}"
# Le stage suit usr/lib/ruxen-wincompat/{arm64/bin/wine,x64/bin/wine,bin/box64}.
python3 userland/wincompat/package.py "$WINCOMPAT_STAGE"
openssl dgst -sha256 -sign "$RUXEN_SIGNING_KEY" -out build/wincompat/ruxen-wincompat.rpk.sig build/wincompat/ruxen-wincompat.rpk
