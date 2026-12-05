#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
: "${RUXEN_SIGNING_KEY:?Indiquer la clé privée de construction hors dépôt}"
mkdir -p build/maps
gcc -std=c11 -O2 -Wall -Wextra userland/maps/ruxen-maps.c -o build/maps/ruxen-maps $(pkg-config --cflags --libs gtk+-3.0 libcurl json-glib-1.0) -lm
python3 scripts/build-rxapp.py userland/maps build/maps/ruxen-maps "${1:-build/maps/paquet}" --rpk
