#!/usr/bin/env bash
# Vérifie la compilation des programmes C de Ruxen avec les vrais en-têtes Linux
# (GTK3, VTE, X11, GStreamer, WebKit…) dans un conteneur Debian bookworm arm64.
# Rien n'est installé dans l'image Ruxen : sert seulement aux contrôles rapides.
#
# Usage : scripts/check-c.sh fichier.c [autre.c…]    (chemins relatifs au dépôt)
#         RUXEN_CHECK_LINK=1 scripts/check-c.sh …     (compile et lie, binaire jeté)
# Prérequis : Docker Desktop lancé. Première exécution : ~3 min (image ruxen-check).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
(( $# )) || { echo "Usage : $0 fichier.c…" >&2; exit 2; }
if ! docker image inspect ruxen-check:bookworm4 >/dev/null 2>&1; then
  docker build --platform linux/arm64 -t ruxen-check:bookworm4 - <<'DOCKER'
FROM debian:bookworm
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev pkg-config \
    libgtk-3-dev libvte-2.91-dev libx11-dev libxi-dev libxext-dev libxrandr-dev libxfixes-dev libxtst-dev \
    libcrypt-dev libwebkit2gtk-4.1-dev libcurl4-openssl-dev libgmime-3.0-dev \
    libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev libnm-dev libpulse-dev \
    libpoppler-glib-dev libxml2-dev libarchive-dev libges-1.0-dev libexif-dev libjson-glib-dev libxss-dev libjson-c-dev libsqlite3-dev && rm -rf /var/lib/apt/lists/*
DOCKER
fi
PKGS="gtk+-3.0 vte-2.91 x11 xi xext xrandr xfixes xtst gstreamer-1.0 gstreamer-video-1.0 gstreamer-pbutils-1.0 webkit2gtk-4.1 gmime-3.0 libcurl gstreamer-app-1.0 gst-editing-services-1.0 poppler-glib libxml-2.0 libarchive libexif json-glib-1.0 xscrnsaver gio-2.0 gio-unix-2.0 json-c sqlite3 gstreamer-controller-1.0"
mode="-fsyntax-only"; [[ "${RUXEN_CHECK_LINK:-0}" == 1 ]] && mode="-o /tmp/a.out"
status=0
for f in "$@"; do
  echo "== $f"
  docker run --rm --platform linux/arm64 -v "$ROOT:/w:ro" -w /w ruxen-check:bookworm4 sh -c \
    "gcc -std=gnu11 -O2 -Wall -Wextra -I userland/gfx $mode '$f' \$(pkg-config --cflags --libs $PKGS) -lm -lcrypt" || status=1
done
exit $status
