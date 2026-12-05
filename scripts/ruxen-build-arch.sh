#!/usr/bin/env bash
# Architecture du bureau Linux Ruxen, indépendante de Ruxen Native.
ruxen_set_arch() {
    case "$1" in
      arm64|aarch64) RUXEN_ARCH=arm64; RUXEN_GRUB_TARGET=arm64-efi; RUXEN_EFI_FILE=BOOTAA64.EFI
          RUXEN_SERIAL=ttyAMA0; RUXEN_CONSOLE_ARGS=console=ttyAMA0 ;;
      amd64|x86_64) RUXEN_ARCH=amd64; RUXEN_GRUB_TARGET=x86_64-efi; RUXEN_EFI_FILE=BOOTX64.EFI
          RUXEN_SERIAL=ttyS0; RUXEN_CONSOLE_ARGS='console=tty0 console=ttyS0,115200' ;;
      *) printf 'Architecture bureau non prise en charge : %s\n' "$1" >&2; return 2 ;;
    esac
    RUXEN_PLATFORM="linux/$RUXEN_ARCH"
    export RUXEN_ARCH RUXEN_PLATFORM RUXEN_GRUB_TARGET RUXEN_EFI_FILE RUXEN_SERIAL RUXEN_CONSOLE_ARGS
}
ruxen_verify_linux_image() {
    local file="$1" offset expected magic
    if [[ "$RUXEN_ARCH" == amd64 ]]; then offset=514; expected=48647253
    else offset=56; expected=41524d64; fi
    magic=$(od -An -tx1 -j "$offset" -N 4 "$file" | tr -d '[:space:]')
    if [[ "$magic" != "$expected" ]]; then
        printf 'Noyau Linux incompatible avec %s : %s\n' "$RUXEN_ARCH" "$file" >&2
        return 2
    fi
}
ruxen_write_console() {
    local destination="$1" service
    if [[ "$RUXEN_ARCH" == amd64 ]]; then
        for service in "$destination/etc/console-login.svc" "$destination/etc/services.d/20-console.svc"; do
            if [[ -f "$service" ]]; then sed -i "s/ttyAMA0/$RUXEN_SERIAL/g" "$service"; fi
        done
    fi
    printf '%s\n' "$RUXEN_ARCH" > "$destination/etc/ruxen-architecture"
}
