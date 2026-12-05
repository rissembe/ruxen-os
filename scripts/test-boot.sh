#!/usr/bin/env bash
# Test de démarrage de l'image disque sur la console série QEMU.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LOG="$(mktemp "${TMPDIR:-/tmp}/ruxen-boot.XXXXXX")"
trap 'rm -f "$LOG"' EXIT

ROOT_TEST_PASSWORD="${RUXEN_TEST_ROOT_PASSWORD:-${RUXEN_ROOT_PASSWORD:-}}"
if [[ -z "$ROOT_TEST_PASSWORD" && "${RUXEN_TEST_USER:-}" == root ]]; then
    ROOT_TEST_PASSWORD="${RUXEN_TEST_PASSWORD:-}"
fi
if [[ -n "${RUXEN_TEST_USER:-}" && -z "$ROOT_TEST_PASSWORD" ]]; then
    printf 'ÉCHEC : fournir RUXEN_TEST_ROOT_PASSWORD pour tester le mode login en root\n' >&2
    exit 1
fi
if [[ -n "$ROOT_TEST_PASSWORD" ]]; then
    LOGIN=1
else
    LOGIN=0
fi

if command -v timeout >/dev/null 2>&1; then
    TIMEOUT=(timeout 120)
elif command -v gtimeout >/dev/null 2>&1; then
    TIMEOUT=(gtimeout 120)
else
    printf 'ÉCHEC : commande timeout (ou gtimeout) introuvable\n' >&2
    exit 1
fi

set +e
{
    sleep 30
    if (( LOGIN )); then
        printf 'root\n'
        sleep 2
        printf '%s\n' "$ROOT_TEST_PASSWORD"
        sleep 3
    fi
    printf 'id -u; cat /proc/mounts; ifconfig eth0; poweroff\n'
    sleep 5
} | RUXEN_GUI=0 RUXEN_SNAPSHOT=1 "${TIMEOUT[@]}" "$ROOT/scripts/run-qemu-disk.sh" 2>&1 | tr -d '\r' > "$LOG"
qemu_status=${PIPESTATUS[1]}
set -e

failures=0
check() {
    local label="$1" pattern="$2"
    if grep -Eq "$pattern" "$LOG"; then
        printf 'OK : %s\n' "$label"
    else
        printf 'ÉCHEC : %s\n' "$label"
        failures=$((failures + 1))
    fi
}

check 'bannière Ruxen OS' 'Ruxen OS'
check 'session administrateur (UID 0)' '^0$'
check 'racine montée en lecture seule' '^/dev/[^ ]+ / ext4 ro(,|$)'
check '/data monté en lecture-écriture' '^/dev/[^ ]+ /data ext4 rw(,|$)'
check 'eth0 possède une adresse 10.0.2.x' 'inet (addr:)?10\.0\.2\.[0-9]+'
check 'arrêt QEMU (Power down)' 'Power down'

if (( qemu_status != 0 )); then
    printf 'ÉCHEC : QEMU a quitté avec le code %d (délai ou erreur)\n' "$qemu_status"
    failures=$((failures + 1))
fi

if (( failures > 0 )); then
    # Ne pas afficher la sortie brute : elle peut contenir un identifiant de connexion.
    exit 1
fi
