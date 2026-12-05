#!/usr/bin/env bash
# Forge Ruxen — construit un composant depuis ses sources officielles dans un
# conteneur Debian arm64 (le Mac est arm64 : construction native, pas de cross)
# et produit un paquet .rpk dans build/forge/ (manifeste + root/, comme
# userland/desktop/package-rpk.py) accompagné d'un inventaire des licences.
# L'environnement de construction peut rester Debian : il n'est jamais livré.
#
# Usage : scripts/forge-build.sh <composant>     (recette : forge/<composant>/recipe)
# Prérequis : Docker Desktop lancé, au moins 20 Go libres sur / (vérifié ici).
# Ne quitte ni ne redémarre jamais Docker Desktop.
# Le conteneur est lancé en détaché (nom forge-<composant>) : si la commande est
# interrompue, relancer le script reprend le conteneur en cours (docker wait).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
(( $# == 1 )) || { echo "Usage : $0 <composant>" >&2; exit 2; }
composant=$1
recipe="$ROOT/forge/$composant/recipe"
[ -f "$recipe" ] || { echo "Recette introuvable : forge/$composant/recipe" >&2; exit 2; }

get() { awk -F= -v k="$1" '$1==k {print substr($0, length(k)+2); exit}' "$recipe"; }
version=$(get version); url=$(get url); sha256=$(get sha256)
prefix=$(get prefix); [ -n "$prefix" ] || prefix=/usr
archive=$(get archive); [ -n "$archive" ] || archive=$(basename "$url")
desc=$(get description); licences=$(get licences)
dri_drivers=$(get dri_drivers)
build_deps=$(get build_deps)
meson_options=$(grep '^meson_option=' "$recipe" | sed 's/^meson_option=//' | tr '\n' ' ' || true)
pip_deps=$(grep '^pip_dep=' "$recipe" | sed 's/^pip_dep=//' | tr '\n' ' ' || true)
[ -n "$version" ] && [ -n "$url" ] && [ -n "$sha256" ] \
  || { echo "Recette incomplète : version, url et sha256 sont requis." >&2; exit 2; }

free_kib=$(df -Pk / | tail -n 1 | awk '{print $4}')
if [ "$free_kib" -lt 20971520 ]; then
  echo "Espace disque insuffisant (< 20 Go) : $(df -h / | tail -n 1)" >&2
  exit 1
fi

mkdir -p "$ROOT/build/forge"
out="$ROOT/build/forge"
name="forge-$composant"
rpk="$out/$composant-$version-aarch64.rpk"

if [ -f "$rpk" ] && [ -z "${FORGE_REBUILD:-}" ]; then
  echo "Paquet déjà présent : $rpk (FORGE_REBUILD=1 pour reconstruire)"
  exit 0
fi

if docker ps -q -f "name=^${name}$" | grep -q .; then
  echo ">> conteneur $name déjà en cours : attente de la fin (reprise)"
else
  docker ps -aq -f "name=^${name}$" | grep -q . && docker rm -f "$name" >/dev/null
  echo ">> Forge : $composant $version depuis $url"
  # Tout le travail se fait DANS le conteneur (commandes en ligne, comme
  # scripts/build-kernel.sh) ; la recette est passée par l'environnement.
  docker run -d --name "$name" --platform linux/arm64 \
    -e FORGE_DRYRUN="${FORGE_DRYRUN:-0}" \
    -e FORGE_COMPOSANT="$composant" -e FORGE_VERSION="$version" \
    -e FORGE_URL="$url" -e FORGE_SHA256="$sha256" -e FORGE_ARCHIVE="$archive" \
    -e FORGE_PREFIX="$prefix" -e FORGE_DESC="$desc" -e FORGE_LICENCES="$licences" \
    -e FORGE_DRI_DRIVERS="$dri_drivers" \
    -e FORGE_BUILD_DEPS="$build_deps" -e FORGE_MESON_OPTIONS="$meson_options" \
    -e FORGE_PIP_DEPS="$pip_deps" \
    -v "$out:/out" debian:bookworm bash -euc '
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    # shellcheck disable=SC2086
    apt-get install -y -qq --no-install-recommends $FORGE_BUILD_DEPS >/dev/null
    # meson récent via pip (bookworm embarque un meson trop vieux pour Mesa 26.x)
    pip3 install -q --break-system-packages "meson>=1.5,<2" mako packaging pyyaml $FORGE_PIP_DEPS
    mkdir -p /tmp/forge && cd /tmp/forge
    curl -fL --retry 2 "$FORGE_URL" -o "$FORGE_ARCHIVE"
    printf "%s  %s\n" "$FORGE_SHA256" "$FORGE_ARCHIVE" | sha256sum -c -
    tar -xf "$FORGE_ARCHIVE"
    src=$(tar -tf "$FORGE_ARCHIVE" | head -n 1 | cut -d/ -f1)
    cd "$src"
    if [ "${FORGE_DRYRUN:-0}" = 1 ]; then
      cp meson.build /out/ 2>/dev/null || true
      find . -maxdepth 2 \( -iname '*licen*' -o -iname 'COPYING*' \) > /out/licences-trouvees.txt 2>/dev/null || true
    fi
    # shellcheck disable=SC2086
    meson setup build --prefix="$FORGE_PREFIX" $FORGE_MESON_OPTIONS
    [ "${FORGE_DRYRUN:-0}" = 1 ] && { echo DRYRUN_OK; exit 0; }
    ninja -C build
    DESTDIR=/tmp/stage ninja -C build install
    dri=/tmp/stage$FORGE_PREFIX/lib/$(gcc -dumpmachine)/dri
    # Contrôles : pas de llvmpipe (donc pas de LLVM), les pilotes voulus présents.
    if ls "$dri"/*llvmpipe* >/dev/null 2>&1; then
      echo "ERREUR : llvmpipe présent malgré -Dllvm=disabled" >&2; exit 1
    fi
    # shellcheck disable=SC2086
    for d in $FORGE_DRI_DRIVERS; do
      ls "$dri/${d}_dri.so" >/dev/null 2>&1 || { echo "ERREUR : pilote ${d}_dri.so absent" >&2; exit 1; }
    done
    # Paquet .rpk : manifeste + root/ (format de userland/desktop/package-rpk.py)
    mkdir -p /tmp/pkg
    cp -a /tmp/stage /tmp/pkg/root
    # Allègement runtime : pas d en-têtes, de manuels ni d outils dans le paquet.
    rm -rf /tmp/pkg/root$FORGE_PREFIX/include /tmp/pkg/root$FORGE_PREFIX/share/man /tmp/pkg/root$FORGE_PREFIX/bin
    docdir=/tmp/pkg/root$FORGE_PREFIX/share/doc/$FORGE_COMPOSANT
    mkdir -p "$docdir"
    for f in LICENSE COPYING docs/licenses.rst docs/license.rst; do
      if [ -f "$f" ]; then cp "$f" "$docdir/$(basename "$f")"; fi
    done
    if [ -d licenses ]; then cp -r licenses "$docdir/licenses"; fi
    if [ ! -d licenses ] && [ ! -f LICENSE ] && [ ! -f COPYING ] && [ ! -f docs/licenses.rst ] && [ ! -f docs/license.rst ]; then
      echo "ERREUR : aucun fichier de licence trouvé dans les sources" >&2; exit 1
    fi
    kib=$(du -sk /tmp/pkg/root | cut -f1)
    cat > /tmp/pkg/manifest <<EOF
format=rpk-1
name=$FORGE_COMPOSANT
version=$FORGE_VERSION
arch=aarch64
installed_kib=$kib
description=$FORGE_DESC
source=$FORGE_URL
source_sha256=$FORGE_SHA256
licenses=$FORGE_LICENCES
EOF
    tar -czf "/out/$FORGE_COMPOSANT-$FORGE_VERSION-aarch64.rpk" -C /tmp/pkg manifest root
    if [ -d licenses ]; then
      { ls licenses; printf '%s\n' '---'; find licenses -type f -exec cat {} +; } > "/out/$FORGE_COMPOSANT-$FORGE_VERSION-licences.txt"
    else
      for f in docs/licenses.rst docs/license.rst LICENSE COPYING; do
        if [ -f "$f" ]; then cp "$f" "/out/$FORGE_COMPOSANT-$FORGE_VERSION-licences.txt"; break; fi
      done
    fi
    echo "PAQUET=/out/$FORGE_COMPOSANT-$FORGE_VERSION-aarch64.rpk"
    du -h "/out/$FORGE_COMPOSANT-$FORGE_VERSION-aarch64.rpk"
    echo "installed_kib=$kib"
    ls "$dri"
  ' >/dev/null
fi

# Attendre la fin du conteneur en suivant ses logs (reprend après interruption).
docker logs -f "$name"
rc=$(docker wait "$name")
docker rm -f "$name" >/dev/null
if [ "$rc" != 0 ]; then
  echo "Échec de la forge (rc=$rc). Relancez scripts/forge-build.sh $composant pour reprendre." >&2
  exit "$rc"
fi
[ -f "$rpk" ] || { echo "Échec : $rpk absent." >&2; exit 1; }
echo "OK -> $rpk"
tar -tzf "$rpk" | head -n 5
echo "... ($(tar -tzf "$rpk" | wc -l) entrées au total)"
