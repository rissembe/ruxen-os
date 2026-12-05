#!/usr/bin/env bash
# Test destructif UNIQUEMENT sur des fichiers image dans mktemp ; à lancer par Russel.
set -euo pipefail
umask 077
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
: "${RUXEN_TEST_PASSWORD:?Définir RUXEN_TEST_PASSWORD pour le compte de test}"
for tool in qemu-system-aarch64 mcopy truncate nc; do command -v "$tool" >/dev/null || { echo "Outil manquant : $tool" >&2; exit 1; }; done
FIRMWARE="${RUXEN_FIRMWARE:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
[[ -f "$FIRMWARE" && -f "$ROOT/images/os.img" ]] || { echo 'Firmware ou images/os.img manquant' >&2; exit 1; }
# Chaque essai pèse environ 5 Go (copie de os.img + disque cible) : on ne garde
# que les RUXEN_TEST_KEEP essais précédents (1 par défaut, utile pour
# test-desktop.py --reuse), en épargnant un dossier qu'un QEMU utilise encore.
keep="${RUXEN_TEST_KEEP:-1}"
n=0
while IFS= read -r old; do
  n=$((n + 1))
  (( n <= keep )) && continue
  [[ "$(basename "$old")" == ruxen-install.?????? ]] || continue
  pgrep -f "$old/" >/dev/null && continue
  rm -rf -- "$old"
done < <(ls -1dt "${TMPDIR:-/tmp}"/ruxen-install.* 2>/dev/null)
TEST_DIR="$(mktemp -d "${TMPDIR:-/tmp}/ruxen-install.XXXXXX")"
trap '[[ -n "${qemu_pid:-}" ]] && kill "$qemu_pid" 2>/dev/null || :; rm -f "$TEST_DIR/answers"; echo "Journaux de test : $TEST_DIR"' EXIT
cp "$ROOT/images/os.img" "$TEST_DIR/live.img"
truncate -s "${RUXEN_TEST_TARGET_SIZE:-20G}" "$TEST_DIR/target.img"
truncate -s 16M "$TEST_DIR/other.img"
truncate -s 64M "$TEST_DIR/vars-live.fd"
truncate -s 64M "$TEST_DIR/vars-target.fd"
cat > "$TEST_DIR/grub.cfg" <<'CFG'
set timeout=0
menuentry 'Ruxen OS Live test' {
    linux /Image console=ttyAMA0 root=/dev/vda2 ro init=/init vt.global_cursor_default=0 logo.nologo quiet loglevel=3 mac80211_hwsim.radios=0 ruxen.live=1 ruxen.autoinstall=1
}
CFG
mcopy -o -i "$TEST_DIR/live.img@@1048576" "$TEST_DIR/grub.cfg" ::/boot/grub/grub.cfg
umask 077
cat > "$TEST_DIR/answers" <<ANS
disk=vdb
user=testuser
host=ruxen-test
locale=1
keyboard=1
password=$RUXEN_TEST_PASSWORD
confirmed=yes
ANS
qemu-system-aarch64 -machine virt,accel=hvf -cpu host -m 2G -display none \
  -serial "file:$TEST_DIR/install-serial.log" -monitor "unix:$TEST_DIR/install-mon.sock,server,nowait" \
  -drive "if=pflash,format=raw,readonly=on,file=$FIRMWARE" -drive "if=pflash,format=raw,file=$TEST_DIR/vars-live.fd" \
  -drive "if=none,id=live,format=raw,file=$TEST_DIR/live.img" -device virtio-blk-pci,drive=live \
  -drive "if=none,id=target,format=raw,file=$TEST_DIR/target.img" -device virtio-blk-pci,drive=target \
  -virtfs "local,path=$TEST_DIR,security_model=none,mount_tag=ruxen-test,readonly=on" &
qemu_pid=$!
ready=0
for ((i=0;i<600;i++)); do
    if grep -q 'STEP 7 Installation terminée' "$TEST_DIR/install-serial.log" 2>/dev/null; then ready=1;break;fi
    if grep -q '^ERROR ' "$TEST_DIR/install-serial.log" 2>/dev/null; then break;fi
    if ! kill -0 "$qemu_pid" 2>/dev/null; then break;fi
    sleep 1
done
(( ready )) || { echo "Installation non terminée ; consulter $TEST_DIR/install-serial.log" >&2; exit 1; }
rm -f "$TEST_DIR/answers"
printf 'quit\n' | nc -U "$TEST_DIR/install-mon.sock" >/dev/null 2>&1 || kill "$qemu_pid" 2>/dev/null || :
wait "$qemu_pid" 2>/dev/null || :
qemu_pid=
mkfifo "$TEST_DIR/console-in"
qemu-system-aarch64 -machine virt,accel=hvf -cpu host -m 2G -display none \
  -serial stdio -monitor "unix:$TEST_DIR/boot-mon.sock,server,nowait" \
  -drive "if=pflash,format=raw,readonly=on,file=$FIRMWARE" -drive "if=pflash,format=raw,file=$TEST_DIR/vars-target.fd" \
  -drive "if=none,id=other,format=raw,file=$TEST_DIR/other.img" -device virtio-blk-pci,drive=other \
  -drive "if=none,id=target,format=raw,file=$TEST_DIR/target.img" -device virtio-blk-pci,drive=target \
  < "$TEST_DIR/console-in" > "$TEST_DIR/boot-serial.log" 2>&1 &
qemu_pid=$!
exec 3> "$TEST_DIR/console-in"
login_ready=0
for ((i=0;i<120;i++)); do
    if grep -q 'login:' "$TEST_DIR/boot-serial.log" 2>/dev/null; then login_ready=1;break;fi
    sleep 1
done
(( login_ready )) || { echo 'Login cible non observé' >&2; exit 1; }
printf 'testuser\n' >&3
sleep 1
printf '%s\n' "$RUXEN_TEST_PASSWORD" >&3
sleep 2
printf 'id; grep " /data " /proc/mounts; if cd "$HOME" && [ -w . ]; then echo RUXEN_HOME_OK; fi\n' >&3
uid_ok=0
for ((i=0;i<20;i++)); do
    if grep -q 'uid=1000' "$TEST_DIR/boot-serial.log" && grep -q '^RUXEN_HOME_OK' "$TEST_DIR/boot-serial.log" && grep -q '^/dev/vdb4 /data ext4 rw' "$TEST_DIR/boot-serial.log"; then uid_ok=1;break;fi
    sleep 1
done
(( uid_ok )) || { echo 'Login ou accès au dossier personnel non validé' >&2; exit 1; }
printf 'quit\n' | nc -U "$TEST_DIR/boot-mon.sock" >/dev/null 2>&1 || kill "$qemu_pid" 2>/dev/null || :
wait "$qemu_pid" 2>/dev/null || :
qemu_pid=
echo 'OK : installation dans target.img temporaire, boot cible et login utilisateur vérifiés.'
