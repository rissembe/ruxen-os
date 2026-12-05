#!/usr/bin/env bash
copy_desktop_payload() {
    local dst="$1" payload="$ROOT/build/desktop"
    [[ -f "$payload/packages/ruxen-desktop.rpk" && -f "$payload/development.pub" ]] || { echo 'Paquets Ruxen manquants : scripts/build-desktop.sh' >&2; return 1; }
    mkdir -p "$dst/usr/share/ruxen/packages" "$dst/etc/ruxen/keys"
    cp "$payload/packages/"* "$dst/usr/share/ruxen/packages/"
    cp "$payload/packages.tsv" "$dst/usr/share/ruxen/components.tsv"
    cp "$payload/unpacked-kib" "$dst/usr/share/ruxen/"
    cp "$payload/development.pub" "$dst/etc/ruxen/keys/build.pem"
    # BusyBox applets are symlinks to one binary: never copy through these links.
    for tool in sgdisk mke2fs mkfs.vfat fsck.fat e2fsck; do rm -f "$dst/bin/$tool"; done
    cp -a "$payload/live-tools/." "$dst/"
    cp "$ROOT/userland/desktop/assets/installer.ppm" "$dst/usr/share/ruxen/installer.ppm"
    if [[ ! -e "$dst/dev/null" ]]; then mknod -m 666 "$dst/dev/null" c 1 3; fi
    if [[ ! -e "$dst/dev/urandom" ]]; then mknod -m 666 "$dst/dev/urandom" c 1 9; fi
    chroot "$dst" /bin/sgdisk --version
    chroot "$dst" /bin/mke2fs -V
    printf '16777216\n' > "$dst/etc/ruxen/min-disk-sectors"
}
