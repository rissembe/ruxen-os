#!/usr/bin/env bash
# Ruxen OS — test Wi-Fi de bout en bout sous QEMU avec mac80211_hwsim.
#
# Principe : le noyau Ruxen inclut CONFIG_MAC80211_HWSIM=y. Avec le paramètre
# noyau `mac80211_hwsim.radios=2`, QEMU crée deux radios virtuelles (wlan0, wlan1)
# dans la VM. Un hostapd tourne sur wlan0 (point d'accès « RuxenTest », WPA2),
# et l'autre radio (wlan1) se connecte via /etc/ruxen-network wifi-connect.
#
# Ce script NE LANCE PAS la VM tout seul : il est exécuté après
# intégration (le build complet et QEMU sont son rôle). Il peut aussi être
# lancé à la main sur le Mac :  bash scripts/test-wifi.sh
#
# Prérequis :
#   - images/Image et images/initramfs.cpio.gz à jour (scripts/rebuild-all.sh)
#   - qemu-system-aarch64 (brew install qemu)
#   - hostapd dans l'image (paquet Debian hostapd) ou lancé sur l'hôte si test
#     croisé ; ici hostapd tourne DANS la VM sur wlan0.
#   - mot de passe de test fourni par la variable RUXEN_TEST_WIFI_PASSWORD
#     (jamais écrit dans le dépôt).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${1:-$ROOT/images/Image}"
INITRD="$ROOT/images/initramfs.cpio.gz"
SSID="${RUXEN_TEST_WIFI_SSID:-RuxenTest}"
PASS="${RUXEN_TEST_WIFI_PASSWORD:-}"

if [[ -z "$PASS" ]]; then
    echo "ÉCHEC : fournir le mot de passe de test via RUXEN_TEST_WIFI_PASSWORD" >&2
    exit 1
fi
if [[ ! -f "$KERNEL" || ! -f "$INITRD" ]]; then
    echo "ÉCHEC : $KERNEL ou $INITRD absent (scripts/rebuild-all.sh d'abord)" >&2
    exit 1
fi
command -v qemu-system-aarch64 >/dev/null || { echo "ÉCHEC : qemu-system-aarch64 absent" >&2; exit 1; }

LOG="$(mktemp "${TMPDIR:-/tmp}/ruxen-wifi.XXXXXX")"
trap 'rm -f "$LOG"' EXIT

# Script injecté dans la VM : hostapd sur wlan0, connexion sur wlan1.
read -r -d '' VM_SCRIPT <<EOF || true
set -x
ip link set lo up
# Radio 0 = point d'accès, radio 1 = station de test.
cat > /run/hostapd.conf <<CONF
interface=wlan0
driver=nl80211
ssid=$SSID
channel=6
hw_mode=g
wpa=2
wpa_passphrase=$PASS
wpa_key_mgmt=WPA-PSK
rsn_pairwise=CCMP
CONF
hostapd -B /run/hostapd.conf
sleep 2
ip link set wlan0 up
ip addr add 10.42.0.1/24 dev wlan0
# DHCP minimal pour la station : dnsmasq absent, on teste d'abord l'association.
printf '%s\n' '$PASS' | /etc/ruxen-network wifi-connect '$SSID' && echo WIFI_CONNECT_OK || echo WIFI_CONNECT_FAIL
/etc/ruxen-network status
/etc/ruxen-network wifi-list
EOF

# On emballe le script dans l'initrd via un deuxième cpio concaténé.
WORK="$(mktemp -d "${TMPDIR:-/tmp}/ruxen-wifi-initrd.XXXXXX")"
trap 'rm -f "$LOG"; rm -rf "$WORK"' EXIT
mkdir -p "$WORK/init"
printf '%s\n' "$VM_SCRIPT" > "$WORK/init/ruxen-wifi-test"
chmod 755 "$WORK/init/ruxen-wifi-test"
# L'init de Ruxen monte /proc /sys /dev puis ouvre un shell ; on branche le test
# via rdinit si disponible, sinon on documented : lancer à la main dans le shell.
( cd "$WORK" && find . | cpio -o -H newc --quiet ) > "$WORK/extra.cpio"
cat "$INITRD" "$WORK/extra.cpio" | gzip > "$WORK/initramfs-test.cpio.gz"

echo ">> Démarrage QEMU (2 radios hwsim, console série dans $LOG)"
echo ">> Dans la VM : /init/ruxen-wifi-test  (ou login puis cette commande)"
qemu-system-aarch64 -machine virt,accel=hvf -cpu host -m 1G -nographic \
    -netdev user,id=net0 -device virtio-net-pci,netdev=net0 \
    -kernel "$KERNEL" -initrd "$WORK/initramfs-test.cpio.gz" \
    -append "console=ttyAMA0 rdinit=/init mac80211_hwsim.radios=2" \
    2>&1 | tee "$LOG" &
QEMU_PID=$!

# Arrêt automatique après 90 s : le test est visuel (WIFI_CONNECT_OK dans le log).
sleep 90
kill "$QEMU_PID" 2>/dev/null || true
if grep -q 'WIFI_CONNECT_OK' "$LOG"; then
    echo "SUCCÈS : association Wi-Fi hwsim + wifi-connect OK"
    exit 0
fi
echo "ÉCHEC : WIFI_CONNECT_OK absent du journal $LOG (voir ci-dessus)"
exit 1
