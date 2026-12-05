#!/usr/bin/env bash
# Génère UNIQUEMENT un fichier UKI x86-64 pour la recette Secure Boot, slot A stable.
# Ne monte rien, ne touche à aucune variable UEFI et n'écrit sur aucun disque brut.
set -euo pipefail
umask 077
[[ $# == 6 ]] || { echo "Usage : $0 noyau initramfs UUID-ESP clé-privée certificat-PEM sortie.efi" >&2; exit 2; }
k=$1; i=$2; part=$3; key=$4; cert=$5; out=$6
[[ $part =~ ^[[:xdigit:]]{8}-[[:xdigit:]]{4}-[[:xdigit:]]{4}-[[:xdigit:]]{4}-[[:xdigit:]]{12}$ ]] || exit 2
for f in "$k" "$i" "$key" "$cert"; do [[ -f "$f" && ! -L "$f" && -r "$f" && -s "$f" ]] || exit 2; done
[[ $out == *.efi && ! -e $out && ! -L $out ]] || exit 2
[[ "$(stat -c '%a' "$key")" =~ ^[46]00$ ]] || { echo "Clé privée : mode 400 ou 600 exigé." >&2; exit 2; }
for tool in ukify sbverify; do command -v "$tool" >/dev/null; done
stub=/usr/lib/systemd/boot/efi/linuxx64.efi.stub
[[ -f $stub ]] || { echo "systemd-stub x86-64 absent." >&2; exit 2; }
tmp=$(mktemp -d -- "$(dirname -- "$out")/.ruxen-uki.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
printf 'ID=ruxen\nNAME="Ruxen Desktop (essai Secure Boot)"\n' > "$tmp/os-release"
printf 'rdinit=/init ruxen.esp=PARTUUID=%s ruxen.boot=A ruxen.attempt=0 ruxen.rollback=0 panic=10 vt.global_cursor_default=0 logo.nologo quiet loglevel=3 console=tty0 console=ttyS0,115200\n' "$part" > "$tmp/cmdline"
ukify build --stub="$stub" --linux="$k" --initrd="$i" --cmdline="@$tmp/cmdline" \
    --os-release="@$tmp/os-release" --secureboot-private-key="$key" \
    --secureboot-certificate="$cert" --output="$tmp/Ruxen.efi"
sbverify --cert "$cert" "$tmp/Ruxen.efi"
# Publication sans écraser un fichier, périphérique ou lien existant.
ln -- "$tmp/Ruxen.efi" "$out"
printf 'UKI signé : %s (signature vérifiée, démarrage non testé)\n' "$out"

