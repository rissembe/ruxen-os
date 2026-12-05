#!/usr/bin/env bash
# Publication locale atomique ; aucun transfert public exécuté ici.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
: "${RUXEN_SIGNING_KEY:?Chemin de clé privée requis}"
: "${RUXEN_UPDATE_URL:?URL publique ou passerelle de développement}"
branch=${1:-stable}
[[ "$branch" == stable || "$branch" == beta ]]
manifest=build/update/latest.json
version=$(python3 -c 'import json; print(json.load(open("build/update/latest.json"))["version"])')
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
image="build/update/ruxen-$version.img"
out="server/www/channels/$branch"
mkdir -p "$out" server/www/images
# Vérifie les sorties avant publication, y compris si une URL doit changer.
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
openssl pkey -in "$RUXEN_SIGNING_KEY" -pubout -out "$work/public.pem" >/dev/null
openssl dgst -sha256 -verify "$work/public.pem" -signature "$manifest.sig" "$manifest" >/dev/null
openssl dgst -sha256 -verify "$work/public.pem" -signature "$image.sig" "$image" >/dev/null
python3 - "$manifest" "$work/notes" <<'PY'
import json, sys
from pathlib import Path
m=json.loads(Path(sys.argv[1]).read_text())
Path(sys.argv[2]).write_text('\n'.join(m['highlights'])+'\n')
PY
title=$(python3 -c 'import json; print(json.load(open("build/update/latest.json"))["title"])')
python3 server/manifest.py "$image" --version "$version" --title "$title" --highlights "$work/notes" \
 --url "${RUXEN_UPDATE_URL%/}/images/ruxen-$version.img" \
 --notes-url "${RUXEN_UPDATE_URL%/}/notes/$version.html" --output "$work/latest.json"
openssl dgst -sha256 -sign "$RUXEN_SIGNING_KEY" -out "$work/latest.json.sig" "$work/latest.json"
# Les URL de versions sont immuables : une version différente doit être publiée.
if [[ -f "server/www/images/ruxen-$version.img" ]]; then
 cmp "$image" "server/www/images/ruxen-$version.img"
else
 cp "$image" "server/www/images/ruxen-$version.img.new"
 mv "server/www/images/ruxen-$version.img.new" "server/www/images/ruxen-$version.img"
fi
cp "$image.sig" "server/www/images/ruxen-$version.img.sig"
mkdir -p server/www/notes
python3 - "$work/latest.json" "server/www/notes/$version.html" <<'PY'
import html, json, sys
from pathlib import Path
m=json.loads(Path(sys.argv[1]).read_text())
Path(sys.argv[2]).write_text('<!doctype html><meta charset="utf-8"><title>'+html.escape(m['title'])+'</title><h1>'+html.escape(m['title'])+'</h1><ul>'+''.join('<li>'+html.escape(s)+'</li>' for s in m['highlights'])+'</ul>')
PY
cp "$work/latest.json.sig" "$out/latest.json.sig.new"; cp "$work/latest.json" "$out/latest.json.new"
mv "$out/latest.json.sig.new" "$out/latest.json.sig"; mv "$out/latest.json.new" "$out/latest.json"
if [[ -n "${RUXEN_PUBLISH_PACKAGES:-}" ]]; then
 python3 server/publish-packages.py "$RUXEN_PUBLISH_PACKAGES" --key "$work/public.pem" --url "$RUXEN_UPDATE_URL" --output server/www/packages
 openssl dgst -sha256 -sign "$RUXEN_SIGNING_KEY" -out server/www/packages/index.sig.new server/www/packages/index.new
 mv server/www/packages/index.sig.new server/www/packages/index.sig
 mv server/www/packages/index.new server/www/packages/index
fi
printf 'Canal %s publié localement (%s).\n' "$branch" "$version"
# Hébergement R2 à préparer seulement après le choix de Russel :
# cf --help                 # vérifier la CLI et ses verbes R2 disponibles
# cf <commande R2 validée>  # images/notes d’abord, manifeste et signature en dernier
# Aucun identifiant Cloudflare ni envoi réseau dans ce script.
