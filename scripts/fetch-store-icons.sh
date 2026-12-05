#!/bin/sh
# Télécharge les logos Flathub des applications du catalogue de la Boutique
# dans le dépôt (userland/desktop/config/usr/share/ruxen/store-icons), pour que
# l'image se construise hors ligne. Les icônes sont indépendantes de
# l'architecture : x86_64 d'abord, aarch64 en secours.
set -eu
cd "$(dirname "$0")/.."
out=userland/desktop/config/usr/share/ruxen/store-icons
mkdir -p "$out"
ids=$(grep -o '{"[^"]*","[a-zA-Z0-9_.-]*\.[a-zA-Z0-9_.-]*",' userland/desktop/ruxen-store.h | cut -d'"' -f4 | sort -u)
ok=0 manque=""
for id in $ids; do
    [ -s "$out/$id.png" ] && { ok=$((ok + 1)); continue; }
    for arch in x86_64 aarch64; do
        if curl -fsSL --max-time 20 -o "$out/$id.png.tmp" \
            "https://dl.flathub.org/repo/appstream/$arch/icons/128x128/$id.png"; then
            mv "$out/$id.png.tmp" "$out/$id.png"; break
        fi
    done
    rm -f "$out/$id.png.tmp"
    if [ -s "$out/$id.png" ]; then ok=$((ok + 1)); else manque="$manque $id"; fi
done
echo "Logos présents : $ok"
[ -z "$manque" ] || echo "Sans logo :$manque"
