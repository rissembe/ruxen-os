#!/usr/bin/env bash
# Ruxen OS — compile le noyau Linux aarch64 dans un conteneur Linux (Docker) -> images/Image
# Prérequis : Docker Desktop lancé. Usage : scripts/build-kernel.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VER="${KVER:-6.12.99}"
CFG="$ROOT/kernel/config-aarch64-v6.12.99"
SRC="$ROOT/kernel/linux-$VER"

if [ ! -d "$SRC" ]; then
  if [ -f "$ROOT/build/linux-$VER.tar.xz" ]; then
    echo ">> Réutilisation de l'archive existante build/linux-$VER.tar.xz"
  else
    echo ">> Téléchargement des sources Linux $VER"
    curl -fL "https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-$VER.tar.xz" -o "$ROOT/build/linux-$VER.tar.xz"
  fi
  tar -xf "$ROOT/build/linux-$VER.tar.xz" -C "$ROOT/kernel"
fi
cp "$CFG" "$SRC/.config"

# Compilation native arm64 dans un conteneur Ubuntu (le Mac est arm64 : pas de cross-compilation)
docker run --rm --platform linux/arm64 -v "$ROOT:/work" -w "/work/kernel/linux-$VER" ubuntu:22.04 bash -euc '
  apt-get update -qq
  DEBIAN_FRONTEND=noninteractive apt-get install -y -qq build-essential bc bison flex libssl-dev libelf-dev libncurses-dev dwarves xz-utils >/dev/null
  make olddefconfig
  for option in DRM DRM_KMS_HELPER DRM_GEM_SHMEM_HELPER DRM_FBDEV_EMULATION DRM_SIMPLEDRM DRM_VIRTIO_GPU DRM_VIRTIO_GPU_KMS SYSFB_SIMPLEFB VIRTIO_INPUT USB_HID WLAN MAC80211_HWSIM WIREGUARD USER_NS NF_TABLES BT \
    DM_CRYPT DM_INTEGRITY BLK_DEV_DM CRYPTO_XTS CRYPTO_AES_ARM64_CE CRYPTO_SHA256_ARM64 CRYPTO_USER_API_SKCIPHER CRYPTO_USER_API_HASH CRYPTO_SERPENT CRYPTO_TWOFISH \
    SQUASHFS SQUASHFS_ZSTD SQUASHFS_XZ OVERLAY_FS BLK_DEV_LOOP \
    EXFAT_FS NTFS3_FS VFAT_FS BTRFS_FS ISO9660_FS UDF_FS HFSPLUS_FS \
    MEDIA_SUPPORT VIDEO_DEV MEDIA_TEST_SUPPORT MEDIA_USB_SUPPORT USB_VIDEO_CLASS V4L_TEST_DRIVERS VIDEO_VIVID SND_USB_AUDIO \
    VIRTUALIZATION KVM VHOST_NET TUN BRIDGE VETH; do
    if ! grep -qx "CONFIG_${option}=y" .config; then
      echo "Erreur : CONFIG_${option}=y absent après olddefconfig (dépendance Kconfig non satisfaite)." >&2
      exit 1
    fi
  done
  make -j"$(nproc)" Image
'
mkdir -p "$ROOT/images"
cp "$SRC/arch/arm64/boot/Image" "$ROOT/images/Image"
echo "OK -> images/Image"
