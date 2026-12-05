#!/usr/bin/env bash
# HP v2 : snapshot des sources, nouvelles sorties locales, aucun disque physique.
set -euo pipefail
umask 077
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
candidate="$ROOT/build/x86-linux-hp-drivers"
out="$ROOT/build/hp-amd64-v2"
test -f "$candidate/exit-status" && test "$(cat "$candidate/exit-status")" = 0 &&
    test -s "$candidate/Image" && test -d "$candidate/module-root/lib/modules" ||
    { echo 'Noyau et modules radio non terminés ou non concordants.' >&2; exit 1; }
mkdir -p "$out"
[[ ! -e "$out/workspace" && ! -L "$out/workspace" ]] ||
    { echo 'Une recette a déjà démarré ; vérifier workspace et le journal.' >&2; exit 1; }
free=$(df -k "$ROOT" | awk 'END {print int($4/1048576)}')
test "$free" -ge 20 || { echo 'Prévoir au moins 20 Gio libres pour assembler et tester cette image.' >&2; exit 1; }
work=$(mktemp -d "$HOME/Developpement-perso/.ruxen-hp-v2.XXXXXX")
printf '%s\n' "$work" > "$out/workspace"
# Seulement le code et les ressources du système : aucune signature ni sortie antérieure.
rsync -a --exclude=.git --exclude=/build --exclude=/images --exclude=/forge \
  --exclude=node_modules --exclude=.env --exclude=.DS_Store "$ROOT/" "$work/"
mkdir -p "$work/images" "$work/build/x86-linux-hp-drivers" "$work/build/signing"
cp "$candidate/Image" "$work/images/Image"
cp "$candidate/Image" "$work/build/x86-linux-hp-drivers/Image"
cp -R "$candidate/module-root" "$work/build/x86-linux-hp-drivers/"
openssl genrsa -out "$work/build/signing/development.pem" 3072 >/dev/null 2>&1
printf '%s\n' 'Détection automatique des cartes Wi-Fi et Bluetooth prises en charge.' 'Bureau adapté aux petits écrans et barre des tâches repositionnable.' 'Indicateurs de performance pour la recette privée.' > "$out/notes.txt"
export RUXEN_ARCH=amd64 RUXEN_X86_HP_HARDWARE=1 RUXEN_VERSION_ID=0.3.1
export RUXEN_UPDATE_URL=https://ruxen-hp-test.invalid RUXEN_UPDATE_TITLE="Ruxen Desktop HP — essai 2"
export RUXEN_UPDATE_HIGHLIGHTS="$out/notes.txt" RUXEN_SIGNING_KEY="$work/build/signing/development.pem"
# Aucun mot de passe n'est injecté dans l'image live de construction ou les arguments Docker.
unset RUXEN_PASSWORD RUXEN_ROOT_PASSWORD RUXEN_REUSE_PACKAGES RUXEN_UPDATE_ONLY
"$work/scripts/rebuild-all.sh"
"$work/scripts/test-boot-x86_64.sh"
python3 "$work/scripts/test-install-x86_64.py" --short-test-password

