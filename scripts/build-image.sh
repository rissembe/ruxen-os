#!/usr/bin/env bash
# Construit une image GPT amorçable, sans montage ni privilèges root.
# Lancer via scripts/rebuild-all.sh pour la cible choisie.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
source "$ROOT/scripts/ruxen-build-arch.sh"
ruxen_set_arch "${RUXEN_ARCH:-arm64}"

if [ "$(uname -s)" != Linux ] || [ "$(dpkg --print-architecture)" != "$RUXEN_ARCH" ]; then
    echo "Erreur : lancer ce script dans un conteneur Linux de la cible demandée." >&2
    exit 1
fi
for tool in sgdisk mformat mmd mcopy mdir minfo od mke2fs mkfs.vfat fsck.fat e2fsck grub-mkstandalone gcc busybox ldd chroot readlink realpath truncate mknod; do
    command -v "$tool" >/dev/null || { echo "Outil manquant : $tool" >&2; exit 1; }
done
export RUXEN_SIGNING_KEY="${RUXEN_SIGNING_KEY:-$ROOT/build/signing/development.pem}"
[[ -f "$RUXEN_SIGNING_KEY" ]] || { echo 'Clé de signature absente : définir RUXEN_SIGNING_KEY ou préparer build/signing/development.pem.' >&2; exit 1; }
: "${RUXEN_UPDATE_URL:?Définir l’URL du serveur de mises à jour}"
: "${RUXEN_UPDATE_TITLE:?Définir le titre commercial}"
: "${RUXEN_UPDATE_HIGHLIGHTS:?Définir le fichier des notes commerciales}"
export RUXEN_UPDATE_URL RUXEN_UPDATE_TITLE RUXEN_UPDATE_HIGHLIGHTS
VERSION_ID="${RUXEN_VERSION_ID:-0.3.0}"
[[ "$VERSION_ID" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo 'Version attendue : majeure.mineure.correctif.' >&2; exit 1; }
[[ ! -e "build/update/ruxen-$VERSION_ID.img" ]] || { echo 'Version déjà construite : archiver la sortie ou changer RUXEN_VERSION_ID.' >&2; exit 1; }
test -f images/Image || { echo "images/Image introuvable" >&2; exit 1; }
ruxen_verify_linux_image images/Image
if [[ "$RUXEN_ARCH" == amd64 ]] && [[ "$(cat build/desktop/architecture 2>/dev/null || true)" != amd64 ]]; then
    echo "Paquet bureau amd64 vérifié requis." >&2; exit 1
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/rootfs"/{bin,dev,proc,sys,etc,tmp,run,var,data,root} "$WORK/esp/EFI/BOOT" "$WORK/data/home/ruxen"
gcc -static -O2 -o "$WORK/rootfs/init" initramfs/init.c
cp "$(command -v busybox)" "$WORK/rootfs/bin/busybox"
for cmd in $("$WORK/rootfs/bin/busybox" --list); do
    [ "$cmd" = busybox ] || ln -sf busybox "$WORK/rootfs/bin/$cmd"
done
cp -R initramfs/etc/. "$WORK/rootfs/etc/"
source scripts/copy-live-tools.sh
copy_live_tools "$WORK/rootfs"
source scripts/copy-desktop-payload.sh
copy_desktop_payload "$WORK/rootfs"
if [[ "${RUXEN_X86_HP_HARDWARE:-0}" == 1 ]]; then
    radio="$ROOT/build/x86-linux-hp-drivers"
    [[ "$RUXEN_ARCH" == amd64 && -d "$radio/module-root/lib/modules" ]] &&
      cmp -s images/Image "$radio/Image" || { echo "Noyau et modules radio x86 non concordants." >&2; exit 1; }
    # Modules dans le live et dans la racine immuable A/B ; pas dans le petit initramfs.
    mkdir -p "$WORK/rootfs/lib/modules"
    cp -a "$radio/module-root/lib/modules/." "$WORK/rootfs/lib/modules/"
fi
# Conserver l’étape bureau intacte ; ses bibliothèques complètent les outils live.
mkdir -p "$WORK/rootfs/usr/bin" "$WORK/rootfs/sbin"
ln -sf /bin/cryptsetup "$WORK/rootfs/sbin/cryptsetup"
cp initramfs/etc/ruxen-updates "$WORK/rootfs/usr/bin/ruxen-update"
install -m 755 initramfs/etc/ruxen-perf "$WORK/rootfs/usr/bin/ruxen-perf"
cp initramfs/etc/ruxen-update "$WORK/rootfs/etc/ruxen-update"
# Contrôler aussi les dépendances après la superposition des outils du bureau.
chroot "$WORK/rootfs" /sbin/cryptsetup --version
chroot "$WORK/rootfs" /bin/jq --version
chroot "$WORK/rootfs" /usr/bin/openssl version
printf 'NAME="Ruxen OS"\nPRETTY_NAME="Ruxen OS %s Horizon"\nID=ruxen\nVERSION_ID=%s\nVERSION="%s (Horizon)"\nVERSION_CODENAME=horizon\n' "$VERSION_ID" "$VERSION_ID" "$VERSION_ID" > "$WORK/rootfs/etc/os-release"
cp initramfs/console-login.svc "$WORK/rootfs/etc/console-login.svc"
# Splash graphique (framebuffer) : compilé ici, copié dans /bin
gcc -static -O2 -o "$WORK/rootfs/bin/ruxen-splash" userland/splash/ruxen-splash.c -lm
gcc -static -O2 -o "$WORK/rootfs/bin/ruxen-setup" userland/setup/ruxen-setup.c -lm
gcc -static -O2 -o "$WORK/rootfs/bin/ruxen-disk-check" userland/setup/ruxen-disk-check.c

# Comptes : si RUXEN_PASSWORD / RUXEN_ROOT_PASSWORD sont définis, les mots de passe sont hachés (SHA-512)
# ici, dans l'image, et la console demande un login. Sinon : console de dev (shell root direct) !
hacher() { printf '%s\n' "$1" | "$WORK/rootfs/bin/busybox" mkpasswd -m sha512 -s; }
if [ -n "${RUXEN_PASSWORD:-}" ] || [ -n "${RUXEN_ROOT_PASSWORD:-}" ]; then
    H_RUXEN='!'; H_ROOT='!'
    [ -n "${RUXEN_PASSWORD:-}" ] && H_RUXEN="$(hacher "$RUXEN_PASSWORD")"
    [ -n "${RUXEN_ROOT_PASSWORD:-}" ] && H_ROOT="$(hacher "$RUXEN_ROOT_PASSWORD")"
    umask 077
    printf 'root:%s:20412:0:99999:7:::\nruxen:%s:20412:0:99999:7:::\n' "$H_ROOT" "$H_RUXEN" > "$WORK/rootfs/etc/shadow"
    umask 022
    chmod 600 "$WORK/rootfs/etc/shadow"
    cp initramfs/console-login.svc "$WORK/rootfs/etc/services.d/20-console.svc"
    echo ">> Console : login activé (mots de passe fournis par l'environnement)"
else
    echo ">> ATTENTION : aucun mot de passe fourni -> console de DEV (shell root direct, sans login)" >&2
fi

ruxen_write_console "$WORK/rootfs"

# La base ne contient jamais l’image qu’elle sert à construire.
"$ROOT/scripts/build-initramfs.sh"
RUXEN_UPDATE_BASE="$WORK/rootfs" "$ROOT/scripts/build-update.sh"
if [[ "${RUXEN_UPDATE_ONLY:-0}" == 1 ]]; then
    echo "OK : mise à jour $VERSION_ID construite, live existant conservé."
    exit 0
fi
cp "build/update/ruxen-$VERSION_ID.img" "$WORK/rootfs/usr/share/ruxen/system.img"
cp "build/update/ruxen-$VERSION_ID.img.sig" "$WORK/rootfs/usr/share/ruxen/system.img.sig"

cat > "$WORK/grub-embedded.cfg" <<'EOF'
# /boot/grub/grub.cfg existe aussi dans le memdisk embarqué de GRUB.
# Chercher le noyau pour sélectionner l'ESP et éviter de recharger ce script.
search --no-floppy --file --set=installed /ruxen-installed.cfg
if [ -n "$installed" ]; then
    set root=$installed
    configfile /ruxen-installed.cfg
fi
search --no-floppy --file --set=root /ruxen-live
configfile /boot/grub/grub.cfg
EOF
mkdir -p "$WORK/esp/boot/grub"
cat > "$WORK/esp/boot/grub/grub.cfg" <<'EOF'
set timeout=3
set default=0
search --no-floppy --file --set=installed /ruxen-installed.cfg
if [ -n "$installed" ]; then
    menuentry 'Démarrer Ruxen OS installé' {
        set root=$installed
        configfile /ruxen-installed.cfg
    }
fi
menuentry 'Installer Ruxen OS / support live' {
    search --no-floppy --file --set=root /ruxen-live
    linux /Image @CONSOLE_ARGS@ root=PARTUUID=@LIVE_ROOT_GUID@ ro init=/init vt.global_cursor_default=0 logo.nologo quiet loglevel=3 mac80211_hwsim.radios=0 ruxen.live=1
}
EOF
# source appartient à configfile ; initrd appartient à linux (pas de modules
# source.mod ou initrd.mod). loadenv fournit load_env ET save_env sur FAT.
grub-mkstandalone -O "$RUXEN_GRUB_TARGET" \
    --modules="part_gpt part_msdos fat search search_fs_file search_fs_uuid normal linux configfile loadenv test echo sleep reboot" -o "$WORK/esp/EFI/BOOT/$RUXEN_EFI_FILE" \
    "boot/grub/grub.cfg=$WORK/grub-embedded.cfg"
cp images/Image "$WORK/esp/Image"
{
    printf '@echo -off\r\n'
    for fs in fs0 fs1 fs2 fs3; do
        printf 'if exist %s:\\EFI\\BOOT\\%s then\r\n' "$fs" "$RUXEN_EFI_FILE"
        printf '    %s:\\EFI\\BOOT\\%s\r\n' "$fs" "$RUXEN_EFI_FILE"
        printf 'endif\r\n'
    done
} > "$WORK/esp/startup.nsh"

# 1 MiB pour GPT au début et à la fin, puis ESP, racine (lecture seule) et données.
SECTOR_SIZE=512
MIB=$((1024 * 1024))
ESP_MIB=512
ROOT_MIB=$(( (($(du -sk "$WORK/rootfs" | cut -f1) * 12 / 10 / 1024 + 255) / 128) * 128 ))
(( ROOT_MIB >= 512 )) || ROOT_MIB=512
DATA_MIB=128
ESP_SECTORS=$((ESP_MIB * MIB / SECTOR_SIZE))
ROOT_SECTORS=$((ROOT_MIB * MIB / SECTOR_SIZE))
DATA_SECTORS=$((DATA_MIB * MIB / SECTOR_SIZE))
ESP_START=$((MIB / SECTOR_SIZE))
ROOT_START=$((ESP_START + ESP_SECTORS))
DATA_START=$((ROOT_START + ROOT_SECTORS))
ESP_OFFSET=$((ESP_START * SECTOR_SIZE))
ROOT_OFFSET=$((ROOT_START * SECTOR_SIZE))
DATA_OFFSET=$((DATA_START * SECTOR_SIZE))
IMAGE_BYTES=$((MIB + ESP_MIB * MIB + ROOT_MIB * MIB + DATA_MIB * MIB + MIB))

# Réserver 10 % de l'ESP pour les métadonnées FAT et les fichiers futurs.
esp_payload_bytes=$(($(stat -c %s "$WORK/esp/Image") + $(stat -c %s "$WORK/esp/EFI/BOOT/$RUXEN_EFI_FILE") + $(stat -c %s "$WORK/esp/startup.nsh") + $(stat -c %s "$WORK/esp/boot/grub/grub.cfg")))
if (( esp_payload_bytes * 10 > ESP_MIB * MIB * 9 )); then
    echo "Erreur : Image + $RUXEN_EFI_FILE + startup.nsh ($esp_payload_bytes octets) dépassent 90 % de l'ESP (${ESP_MIB} Mio)." >&2
    exit 1
fi

IMAGE=images/os.img
truncate -s "$IMAGE_BYTES" "$IMAGE"
sgdisk --zap-all "$IMAGE" >/dev/null
sgdisk -n "1:$ESP_START:+${ESP_MIB}M" -t 1:ef00 -c 1:ESP \
       -n "2:$ROOT_START:+${ROOT_MIB}M" -t 2:8300 -c 2:rootfs \
       -n "3:$DATA_START:+${DATA_MIB}M" -t 3:8300 -c 3:data "$IMAGE" >/dev/null

live_guid=$(sgdisk -i 2 "$IMAGE" | awk -F': ' '/Partition unique GUID/ {print $2;exit}')
sed -i -e "s/@LIVE_ROOT_GUID@/$live_guid/" -e "s/@CONSOLE_ARGS@/$RUXEN_CONSOLE_ARGS/" "$WORK/esp/boot/grub/grub.cfg"

# mtools écrit directement dans la partition, avec un décalage en octets.
MTOOLS_IMAGE="$IMAGE@@$ESP_OFFSET"
mformat -i "$MTOOLS_IMAGE" -F -T "$ESP_SECTORS" -h 64 -s 32 -v RUXEN_EFI ::
# Le champ FAT32 BPB_TotSec32 doit correspondre exactement à la partition GPT.
minfo -i "$MTOOLS_IMAGE" :: >/dev/null
mdir -i "$MTOOLS_IMAGE" :: >/dev/null
fat_sectors=$(od -An -tu4 -j $((ESP_OFFSET + 32)) -N 4 "$IMAGE" | tr -d '[:space:]')
if [[ "$fat_sectors" != "$ESP_SECTORS" ]]; then
    echo "Erreur : FAT déclare $fat_sectors secteurs, ESP en contient $ESP_SECTORS." >&2
    exit 1
fi
mmd -i "$MTOOLS_IMAGE" ::/EFI ::/EFI/BOOT ::/boot ::/boot/grub
mcopy -i "$MTOOLS_IMAGE" "$WORK/esp/Image" ::/Image
mcopy -i "$MTOOLS_IMAGE" "$WORK/esp/boot/grub/grub.cfg" ::/boot/grub/grub.cfg
printf 'Support live Ruxen\n' > "$WORK/esp/ruxen-live"
mcopy -i "$MTOOLS_IMAGE" "$WORK/esp/ruxen-live" ::/ruxen-live
mcopy -i "$MTOOLS_IMAGE" "$WORK/esp/startup.nsh" ::/startup.nsh
mcopy -i "$MTOOLS_IMAGE" "$WORK/esp/EFI/BOOT/$RUXEN_EFI_FILE" "::/EFI/BOOT/$RUXEN_EFI_FILE"

# mke2fs remplit ext4 depuis un répertoire, sans loop device ni mount.
mke2fs -q -F -t ext4 -b 4096 -d "$WORK/rootfs" \
    -E "offset=$ROOT_OFFSET" "$IMAGE" "$((ROOT_MIB * MIB / 4096))"
chown -R 1000:1000 "$WORK/data/home/ruxen"
# Journal d'installation (aucun secret) : lu plus tard, et envoyé à l'équipe seulement avec le consentement de l'utilisateur.
mkdir -p "$WORK/data/log"
{
    echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) INFO installation de Ruxen OS (scripts/build-image.sh)"
    echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) INFO noyau : $(strings -a images/Image 2>/dev/null | grep -m1 'Linux version' | cut -c1-120)"
    echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) INFO disque : GPT, ESP ${ESP_MIB} Mio, racine ext4 ${ROOT_MIB} Mio (ro), données ${DATA_MIB} Mio"
    if [ -n "${RUXEN_PASSWORD:-}${RUXEN_ROOT_PASSWORD:-}" ]; then
        echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) INFO console : login activé"
    else
        echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) WARN console de développement (shell root sans login)"
    fi
    echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) INFO installation terminée"
} > "$WORK/data/log/install.log"
# Partition de données persistante (/data), seule zone modifiable durablement.
mke2fs -q -F -t ext4 -b 4096 -L ruxen-data -d "$WORK/data" \
    -E "offset=$DATA_OFFSET" "$IMAGE" "$((DATA_MIB * MIB / 4096))"
echo "OK -> $IMAGE"
