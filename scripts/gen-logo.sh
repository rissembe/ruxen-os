#!/usr/bin/env bash
# Génère les variantes du logo Ruxen (scripts/gen-logo.py) dans un conteneur Debian.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
docker run --rm --platform linux/arm64 -v "$ROOT:/work" -w /work debian:bookworm sh -c \
  'apt-get update -qq >/dev/null && apt-get install -y -qq --no-install-recommends python3-pil python3-numpy potrace >/dev/null && python3 scripts/gen-logo.py /work'
