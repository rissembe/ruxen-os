"""Copy only the upstream runtime package files, never the compiler toolchain."""
from pathlib import Path
import os, shutil
root=Path('/payload')
excluded={'etc/passwd','etc/group','etc/shadow','etc/gshadow','etc/hostname','etc/hosts','etc/resolv.conf','etc/fstab','etc/os-release','usr/lib/os-release','etc/machine-id','etc/debian_version','sbin/init','usr/sbin/init','lib/systemd/systemd','usr/lib/systemd/systemd'}
hardlinks={}
for value in Path('/out/package-files.txt').read_text().splitlines():
    relative=value.lstrip('/')
    if relative.startswith(('etc/apt/','etc/dpkg/','etc/init.d/','etc/cron','usr/lib/apt/','usr/share/dpkg/','usr/share/keyrings/debian','var/lib/apt/','var/lib/dpkg/')): continue
    if relative.startswith(('usr/bin/apt','usr/bin/dpkg','usr/sbin/dpkg')): continue
    if relative in {'bin','sbin','lib','lib64'}: continue
    if relative.startswith('usr/lib/gcc/'): continue
    # Configuration propre aux outils Debian (debconf, ucf, motd dynamique…) : Ruxen ne s'en sert pas.
    if relative.startswith(('etc/debconf.conf','etc/ucf.conf','etc/update-motd.d/','etc/menu-methods/','etc/logcheck/','etc/emacs/','etc/apparmor.d/','etc/selinux/','etc/firefox-esr/','etc/skel/','usr/share/icons/hicolor/icon-theme.cache')): continue  # compilateur (cc1, 28 Mo) : paquet ruxen-dev
    if relative in excluded or not relative or relative.startswith(('usr/share/man/','usr/share/info/')) or (relative.startswith('usr/share/doc/') and not relative.endswith('/copyright')): continue
    source=Path(value)
    if not (source.is_file() or source.is_symlink()): continue
    dest=root/relative
    dest.parent.mkdir(parents=True,exist_ok=True)
    if dest.exists() or dest.is_symlink(): dest.unlink()
    if source.is_symlink(): dest.symlink_to(os.readlink(source))
    else:
        # Debian livre certains fichiers en liens physiques (Mesa : ~40 pilotes
        # dri identiques de 24 Mo). Les garder liés évite ~950 Mo de copies.
        st=source.stat(); key=(st.st_dev,st.st_ino)
        if st.st_nlink>1 and key in hardlinks: os.link(hardlinks[key],dest)
        else:
            shutil.copy2(source,dest)
            if st.st_nlink>1: hardlinks[key]=dest
import platform
multiarch = {"aarch64": "aarch64-linux-gnu", "x86_64": "x86_64-linux-gnu"}[platform.machine()]
for source,dest in [('/etc/fonts','etc/fonts'),('/etc/ssl/certs','etc/ssl/certs'),('/etc/alternatives','etc/alternatives'),('/usr/share/mime','usr/share/mime'),('/usr/share/icons','usr/share/icons'),('/var/cache/fontconfig','var/cache/fontconfig'),('/usr/lib/libreoffice','usr/lib/libreoffice'),('/etc/libreoffice','etc/libreoffice'),('/var/lib/libreoffice','usr/share/ruxen/runtime-state/libreoffice'),(f'/usr/lib/{multiarch}/vlc',f'usr/lib/{multiarch}/vlc'),('/usr/lib/locale','usr/lib/locale'),('/usr/share/glib-2.0/schemas','usr/share/glib-2.0/schemas'),(f'/usr/lib/{multiarch}/gdk-pixbuf-2.0/2.10.0',f'usr/lib/{multiarch}/gdk-pixbuf-2.0/2.10.0')]:
    if Path(source).exists():
        target=root/dest
        if target.is_symlink(): target.unlink()
        elif target.exists(): shutil.rmtree(target)
        shutil.copytree(source,target,symlinks=True,dirs_exist_ok=True)
# Liens « alternatives » (libblas.so.3, liblapack.so.3…) : absents des listes de
# fichiers des paquets, ils doivent être recréés, sinon libav ne se charge pas.
import os
for libdir in (f'/usr/lib/{multiarch}','/usr/bin','/usr/sbin'):
    for entry in os.scandir(libdir):
        if entry.is_symlink() and os.readlink(entry.path).startswith('/etc/alternatives/'):
            dest=root/entry.path.lstrip('/')
            if not dest.exists() and not dest.is_symlink() and (root/os.readlink(entry.path).lstrip('/')).is_symlink():
                dest.parent.mkdir(parents=True,exist_ok=True)
                os.symlink(os.readlink(entry.path),dest)
# Index d'icônes hicolor importé : il ignorerait les icônes Ruxen ajoutées ensuite (Navigateur…).
(root/'usr/share/icons/hicolor/icon-theme.cache').unlink(missing_ok=True)
# Split the imported runtime and end-user applications into separate Ruxen packages.
apps=Path('/applications')
for relative in ('usr/lib/firefox-esr','usr/lib/chromium','usr/lib/chromium-browser','usr/lib/libreoffice','usr/share/libreoffice',f'usr/lib/{multiarch}/vlc','usr/share/vlc','usr/bin/firefox','usr/bin/firefox-esr','usr/bin/chromium','usr/bin/libreoffice','usr/bin/lowriter','usr/bin/localc','usr/bin/loimpress','usr/bin/vlc','usr/bin/evince'):
    source=root/relative
    if source.exists() or source.is_symlink():
        dest=apps/relative;dest.parent.mkdir(parents=True,exist_ok=True);shutil.move(str(source),str(dest))

# unix_chkpwd verifies only the invoking account; explicit privilege is needed
# because Ruxen intentionally keeps shadow root-only (no imported group IDs).
for relative in ['sbin/unix_chkpwd','usr/sbin/unix_chkpwd']:
    helper=root/relative
    if helper.exists(): helper.chmod(0o4755)
