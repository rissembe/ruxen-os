#!/usr/bin/env bash
# Compile uniquement Linux pour le bureau Ruxen x86-64 (ni Ruxen Native ni disque réel).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/scripts/ruxen-build-arch.sh"
ruxen_set_arch amd64
JOBS=${RUXEN_KERNEL_JOBS:-2}
[[ "$JOBS" =~ ^[1-4]$ ]] || { echo "RUXEN_KERNEL_JOBS doit valoir 1 à 4" >&2; exit 2; }
FREE_GIB=$(df -k "$ROOT" | awk 'END {print int($4/1048576)}')
[[ "$FREE_GIB" -ge 12 ]] || { echo "Il faut au moins 12 Gio libres pour ce build seul." >&2; exit 2; }
KERNEL_OUT="$ROOT/build/x86-linux"
KERNEL_IMAGE="$ROOT/images/Image"
if [[ "${RUXEN_X86_HP_HARDWARE:-0}" == 1 ]]; then
    KERNEL_OUT="$ROOT/build/x86-linux-hp-drivers"
    KERNEL_IMAGE="$KERNEL_OUT/Image"
elif [[ "${RUXEN_X86_GRAPHICS_CANDIDATE:-0}" == 1 ]]; then
    KERNEL_OUT="$ROOT/build/x86-linux-graphics"
    KERNEL_IMAGE="$KERNEL_OUT/Image"
fi
[[ ! -e "$KERNEL_IMAGE" ]] || { echo "Refus : images/Image existe déjà. Utiliser un espace isolé." >&2; exit 2; }
mkdir -p "$KERNEL_OUT" "$ROOT/images"
docker run --rm --name ruxen-hp-linux-bzimage --platform linux/arm64 --cpus=2 \
    -e JOBS="$JOBS" -e HP_HARDWARE="${RUXEN_X86_HP_HARDWARE:-0}" -v "$KERNEL_OUT:/out" ubuntu:22.04 bash -euc '
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq make gcc gcc-x86-64-linux-gnu binutils-x86-64-linux-gnu bc bison flex libssl-dev libelf-dev xz-utils curl ca-certificates >/dev/null
    cd /tmp
    ver=6.12.99
    curl -fsSL --retry 2 --connect-timeout 15 "https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-$ver.tar.xz" -o source.tar.xz
    printf "%s  source.tar.xz\n" 6a477222c132033381cda981eb0127f29fbcbba17e820283bc21290f8e408629 | sha256sum -c -
    tar -xf source.tar.xz
    rm -f source.tar.xz
    cd "linux-$ver"
    export ARCH=x86_64 CROSS_COMPILE=x86_64-linux-gnu-
    make x86_64_defconfig
    scripts/config --disable MODULES --disable DEBUG_INFO --disable DEBUG_INFO_BTF --disable DEBUG_INFO_DWARF_TOOLCHAIN_DEFAULT --enable DEBUG_INFO_NONE
    for option in EFI EFI_STUB EFIVAR_FS DEVTMPFS DEVTMPFS_MOUNT BLK_DEV_INITRD RD_GZIP \
      EXT4_FS FAT_FS VFAT_FS MSDOS_PARTITION EFI_PARTITION SQUASHFS SQUASHFS_ZSTD SQUASHFS_XZ OVERLAY_FS TMPFS BLK_DEV_LOOP \
      ATA ATA_PIIX SATA_AHCI ATA_SFF SCSI BLK_DEV_SD NVME_CORE BLK_DEV_NVME \
      USB_SUPPORT USB USB_XHCI_HCD USB_XHCI_PCI USB_EHCI_HCD USB_STORAGE USB_UAS HID HID_GENERIC USB_HID \
      PCI VIRTIO VIRTIO_PCI VIRTIO_BLK VIRTIO_NET VIRTIO_INPUT DRM DRM_KMS_HELPER DRM_SIMPLEDRM SYSFB SYSFB_SIMPLEFB DRM_VIRTIO_GPU FB DRM_FBDEV_EMULATION FRAMEBUFFER_CONSOLE \
      TTY VT VT_CONSOLE SERIAL_8250 SERIAL_8250_CONSOLE INPUT_EVDEV PROC_FS SYSFS \
      INET E1000 E1000E R8169 PACKET UNIX NETFILTER NF_TABLES TUN USER_NS NAMESPACES \
      BLK_DEV_DM DM_CRYPT CRYPTO_XTS CRYPTO_AES CRYPTO_SHA256 ZRAM; do
      scripts/config --enable "$option"
    done
    if [[ "$HP_HARDWARE" == 1 ]]; then
      # Le stockage, l’affichage de base et l’USB au démarrage restent intégrés ;
      # udev charge les pilotes radio après montage de la racine et des firmwares.
      for option in MODULES RFKILL CFG80211 MAC80211 HID_MULTITOUCH I2C_HID_ACPI MOUSE_PS2_ELANTECH; do
        scripts/config --enable "$option"
      done
      for option in BT BT_HCIBTUSB IWLWIFI IWLDVM IWLMVM ATH5K ATH9K ATH9K_HTC ATH10K ATH10K_PCI         RTL8192CE RTL8192SE RTL8192DE RTL8723AE RTL8723BE RTL8188EE RTL8192EE RTL8821AE         RTL8XXXU RTW88 RTW88_8822BE RTW88_8723DE RTW88_8821CE RTW89 RTW89_8852AE         BRCMSMAC BRCMFMAC MT76x2E MT7921E USB_RTL8152; do
        scripts/config --module "$option"
      done
      scripts/config --enable BRCMFMAC_PCIE
    fi
    make olddefconfig
    if [[ "$HP_HARDWARE" == 1 ]]; then
      for required in BT BT_HCIBTUSB IWLWIFI IWLDVM IWLMVM ATH9K RTL8723BE RTL8821AE RTW88_8821CE BRCMFMAC; do
        grep -qx "CONFIG_${required}=m" .config || { echo "Module x86 requis absent : $required"; exit 1; }
      done
    fi
    for required in EFI EFI_STUB BLK_DEV_INITRD RD_GZIP EXT4_FS VFAT_FS SQUASHFS SQUASHFS_ZSTD OVERLAY_FS DEVTMPFS \
      SATA_AHCI BLK_DEV_SD USB_XHCI_PCI USB_STORAGE USB_UAS VIRTIO_BLK SERIAL_8250_CONSOLE DRM_SIMPLEDRM DRM_VIRTIO_GPU FB DRM_FBDEV_EMULATION FRAMEBUFFER_CONSOLE; do
      grep -qx "CONFIG_${required}=y" .config || { echo "Configuration x86 requise absente : $required"; exit 1; }
    done
    cp .config /out/config-6.12.99-x86_64
    if [[ "$HP_HARDWARE" == 1 ]]; then
      apt-get install -y -qq kmod >/dev/null
      make -j"$JOBS" bzImage modules
      modules=$(mktemp -d /out/modules-stage.XXXXXX)
      make INSTALL_MOD_PATH="$modules" INSTALL_MOD_STRIP=1 modules_install
      find "$modules/lib/modules" -type l \( -name build -o -name source \) -delete
      [[ ! -e /out/module-root ]] && mv "$modules" /out/module-root
    else
      make -j"$JOBS" bzImage
    fi
    install -m 644 arch/x86/boot/bzImage /out/bzImage
'
ruxen_verify_linux_image "$KERNEL_OUT/bzImage"
install -m 644 "$KERNEL_OUT/bzImage" "$KERNEL_IMAGE"
echo 'OK : noyau Linux x86-64 du bureau produit ; pas encore une image disque.'
