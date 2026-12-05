# Minimal tools needed by the live installer before the application payload exists.
# Wi-Fi : wpa_supplicant + wpa_cli + iw + regdb signée + udhcpc/busybox,
# pour que l'installateur live puisse appeler `ruxen-network wifi-list` / `wifi-connect`.
# Disques et chiffrement : cryptsetup (LUKS2/VeraCrypt), exfatprogs
# (mkfs.exfat, fsck.exfat, exfatlabel), ntfs-3g (mkfs.ntfs, ntfslabel), util-linux
# (blkid, wipefs, lsblk, findmnt, blockdev), e2fsprogs (tune2fs), dosfstools (fatlabel),
# smartmontools (smartctl, facultatif) — pour `ruxen-disk` et le chiffrement à l'installation.
# Paquets Debian correspondants à installer dans l'image (voir Besoins du rapport) :
#   cryptsetup exfatprogs ntfs-3g smartmontools  (util-linux, e2fsprogs, dosfstools déjà là)
from pathlib import Path
import subprocess, re, shutil, os, sys
live=Path('/out/live-tools')
def copy_dependency(src):
    source=Path(src)
    dest=live/str(source).lstrip('/')
    dest.parent.mkdir(parents=True,exist_ok=True)
    if dest.exists() or dest.is_symlink(): return
    if source.is_symlink():
        target=os.readlink(source);dest.symlink_to(target);copy_dependency(target if os.path.isabs(target) else os.path.normpath(str(source.parent/target)))
    else: shutil.copy2(source,dest)
# Outils requis : le live doit pouvoir chiffrer/formater (paquets Debian voir commentaire ci-dessus).
requis=('tar','curl','iw','wpa_supplicant','wpa_cli','wpa_passphrase','rfkill','efibootmgr','openssl',
        'sgdisk','mke2fs','mkfs.vfat','fsck.fat','e2fsck','tune2fs',
        'cryptsetup','mkfs.exfat','fsck.exfat','exfatlabel','mkfs.ntfs','ntfslabel',
        'blkid','wipefs','lsblk','findmnt','blockdev','fatlabel')
# Applets copiées aussi dans bin/ (le moteur appelle ces noms directement ; sans cela
# l'applet BusyBox prendrait le dessus ou le binaire serait écrasé par un lien applet).
applets_bin=('sgdisk','mke2fs','mkfs.vfat','fsck.fat','e2fsck','tune2fs',
             'cryptsetup','mkfs.exfat','fsck.exfat','exfatlabel','mkfs.ntfs','ntfslabel',
             'blkid','wipefs','lsblk','findmnt','blockdev','fatlabel')
for tool in requis:
    executable=shutil.which(tool)
    if not executable:
        raise RuntimeError(tool+' absent : installer le paquet Debian correspondant dans le Dockerfile (voir commentaire en tête de ce script)')
    copy_dependency(executable)
    if tool in applets_bin:
        (live/'bin').mkdir(parents=True,exist_ok=True);shutil.copy2(executable,live/'bin'/tool,follow_symlinks=True)
    text=subprocess.check_output(['ldd',executable],text=True)
    for dep in re.findall(r'(/[^\s()]+)',text): copy_dependency(dep)
# smartmontools est facultatif (« si léger ») : avertissement seulement s'il manque.
smartctl=shutil.which('smartctl')
if smartctl:
    copy_dependency(smartctl)
    (live/'bin').mkdir(parents=True,exist_ok=True);shutil.copy2(smartctl,live/'bin'/'smartctl',follow_symlinks=True)
    text=subprocess.check_output(['ldd',smartctl],text=True)
    for dep in re.findall(r'(/[^\s()]+)',text): copy_dependency(dep)
else:
    print('AVERTISSEMENT: smartctl absent (paquet smartmontools) — `ruxen-disk smart` dira disponible=0',file=sys.stderr)
# udhcpc : binaire dédié ou applet BusyBox (ruxen-network retombe sur /bin/busybox udhcpc).
udhcpc=shutil.which('udhcpc'); busybox=shutil.which('busybox')
if udhcpc:
    copy_dependency(udhcpc)
    text=subprocess.check_output(['ldd',udhcpc],text=True)
    for dep in re.findall(r'(/[^\s()]+)',text): copy_dependency(dep)
elif busybox:
    copy_dependency(busybox)
    text=subprocess.check_output(['ldd',busybox],text=True)
    for dep in re.findall(r'(/[^\s()]+)',text): copy_dependency(dep)
else:
    raise RuntimeError('ni udhcpc ni busybox : DHCP indisponible dans le live')
# regdb signée : indispensable car le noyau a CONFIG_CFG80211_REQUIRE_SIGNED_REGDB=y.
for reg in ('/lib/firmware/regulatory.db','/lib/firmware/regulatory.db.p7s'):
    if not os.path.exists(reg): raise RuntimeError(reg+' absent (paquet wireless-regdb)')
    copy_dependency(reg)
(live/'etc').mkdir(parents=True,exist_ok=True)
shutil.copy2('/etc/mke2fs.conf',live/'etc/mke2fs.conf')
shutil.copytree('/etc/ssl/certs',live/'etc/ssl/certs',symlinks=True,dirs_exist_ok=True)
