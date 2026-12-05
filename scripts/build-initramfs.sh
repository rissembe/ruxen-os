#!/usr/bin/env bash
# Construit images/initramfs.cpio.gz : init maison (C statique) + BusyBox statique (temporaire)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/scripts/ruxen-build-arch.sh"
ruxen_set_arch "${RUXEN_ARCH:-arm64}"
W="$(mktemp -d)"
trap 'rm -rf "$W"' EXIT
mkdir -p "$W"/{bin,dev,proc,sys,etc,tmp,run,var,data}
gcc -static -O2 -o "$W/init" "$ROOT/initramfs/init.c"
cp "$(command -v busybox)" "$W/bin/busybox"
for c in $("$W/bin/busybox" --list); do [ "$c" = busybox ] || ln -sf busybox "$W/bin/$c"; done
cp -R "$ROOT"/initramfs/etc/. "$W/etc/"
source "$ROOT/scripts/copy-live-tools.sh"
copy_live_tools "$W"
mkdir -p "$W/usr/bin"
cp "$ROOT/initramfs/etc/ruxen-updates" "$W/usr/bin/ruxen-update"
install -m 755 "$ROOT/initramfs/etc/ruxen-perf" "$W/usr/bin/ruxen-perf"
cp "$ROOT/initramfs/console-login.svc" "$W/etc/console-login.svc"
# Splash graphique (framebuffer) : compilé ici, copié dans /bin
gcc -static -O2 -o "$W/bin/ruxen-splash" "$ROOT/userland/splash/ruxen-splash.c" -lm
gcc -static -O2 -o "$W/bin/ruxen-setup" "$ROOT/userland/setup/ruxen-setup.c" -lm
gcc -static -O2 -o "$W/bin/ruxen-disk-check" "$ROOT/userland/setup/ruxen-disk-check.c"
ruxen_write_console "$W"
mkdir -p "$ROOT/images"
( cd "$W" && find . | cpio -o -H newc --quiet | gzip -9 ) > "$ROOT/images/initramfs.cpio.gz"
echo "OK -> images/initramfs.cpio.gz"
