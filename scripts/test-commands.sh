#!/bin/sh
# Inventaire des commandes du terminal Ruxen (exécuté DANS le système invité).
# Usage : sh test-commands.sh   → lignes « OK nom » / « MANQUE nom », puis un résumé.
# Les tests de sudo utilisent le mot de passe passé dans $RUXEN_TEST_PW (jamais écrit).
missing=0; total=0
check() { total=$((total+1)); if command -v "$1" >/dev/null 2>&1; then echo "OK $1"; else echo "MANQUE $1"; missing=$((missing+1)); fi; }
for c in \
  sudo su passwd whoami id groups useradd usermod \
  ls cp mv rm mkdir rmdir touch ln chmod chown stat find locate xargs \
  cat less more head tail wc sort uniq cut tr tee diff patch grep egrep sed awk \
  nano vim vi man info which whereis type file \
  tar gzip gunzip bzip2 xz zip unzip zstd 7z \
  curl wget ping ip ss traceroute nslookup dig host ssh scp sftp rsync nc \
  hostname hostnamectl uname uptime date cal timedatectl \
  df du free top htop ps kill killall pkill pgrep nice renice watch \
  lsblk blkid mount umount fdisk mkfs.ext4 fsck lsusb lspci dmesg \
  systemctl service journalctl shutdown reboot poweroff \
  git python3 pip3 pip node npm make gcc cc g++ \
  apt apt-get dpkg flatpak \
  clear reset history alias bc jq tree neofetch xdg-open notify-send; do
  case "$c" in history|alias|type) total=$((total+1)); echo "OK $c (interne)";; *) check "$c";; esac
done
echo "RESUME manquantes=$missing total=$total"
if [ -n "${RUXEN_TEST_PW:-}" ]; then
  printf '%s\n' "$RUXEN_TEST_PW" | sudo -S -p '' true && echo "SUDO_OK" || echo "SUDO_ECHEC"
  printf '%s\n' "$RUXEN_TEST_PW" | sudo -S -p '' id -u | grep -qx 0 && echo "SUDO_ROOT_OK"
  printf '%s\n' "$RUXEN_TEST_PW" | sudo -S -p '' sh -c 'command -v apt >/dev/null && apt --version' >/dev/null 2>&1 && echo "SUDO_APT_OK" || echo "SUDO_APT_ECHEC"
fi
ping -c1 -W3 1.1.1.1 >/dev/null 2>&1 && echo "PING_OK" || echo "PING_ECHEC"
