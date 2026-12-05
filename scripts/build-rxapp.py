#!/usr/bin/env python3
"""Assemblage signé des applications natives Ruxen, sans clé implicite."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile


def empreintes(root):
    lignes = []
    for p in sorted(root.rglob('*'), key=lambda p: p.relative_to(root).as_posix()):
        if p.is_symlink():
            raise ValueError('Les liens symboliques sont interdits')
        if p.is_file() and p.relative_to(root).as_posix() != 'SIGNATURE':
            nom = p.relative_to(root).as_posix()
            if '\n' in nom or '\r' in nom:
                raise ValueError('Nom de fichier invalide')
            lignes.append(hashlib.sha256(p.read_bytes()).hexdigest() + '  ' + nom + '\n')
    return ''.join(lignes).encode()


def signer(fichier, signature, cle):
    subprocess.run(['openssl', 'dgst', '-sha256', '-sign', str(cle), '-out', str(signature), str(fichier)], check=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('source', type=Path)
    ap.add_argument('binaire', type=Path)
    ap.add_argument('sortie', type=Path)
    ap.add_argument('--key', type=Path, default=os.environ.get('RUXEN_SIGNING_KEY'))
    ap.add_argument('--rpk', action='store_true')
    ap.add_argument('--arch', default='aarch64')
    args = ap.parse_args()
    if not args.key:
        ap.error('--key ou RUXEN_SIGNING_KEY obligatoire')
    manifeste = (args.source / 'manifest').read_text(encoding='utf-8')
    m = dict(l.split('=', 1) for l in manifeste.splitlines() if l and not l.startswith('#'))
    for cle in ('id', 'name', 'version', 'exec', 'icon', 'description'):
        if not m.get(cle):
            ap.error('Champ absent : ' + cle)
    if m.get('format') != 'rxapp-1' or not re.fullmatch(r'[A-Za-z0-9._-]+', m['name']):
        ap.error('Format ou nom invalide')
    executable = m['exec'].split()[0]
    if not re.fullmatch(r'bin/[A-Za-z0-9._-]+', executable) or m['icon'] != 'share/icon.svg':
        ap.error('Chemin exec ou icon invalide')
    args.sortie.mkdir(parents=True, exist_ok=True)
    cible = args.sortie / (m['name'] + '.rxapp')
    if cible.exists():
        ap.error('La destination existe déjà : ' + str(cible))
    with tempfile.TemporaryDirectory(dir=args.sortie) as tmp:
        travail = Path(tmp)
        app = travail / cible.name
        (app / 'bin').mkdir(parents=True)
        (app / 'manifest').write_text(manifeste, encoding='utf-8')
        shutil.copytree(args.source / 'share', app / 'share', symlinks=True)
        shutil.copy2(args.binaire, app / executable)
        (app / executable).chmod(0o755)
        inventaire = travail / 'empreintes'
        inventaire.write_bytes(empreintes(app))
        signer(inventaire, app / 'SIGNATURE', args.key)
        desktop = ('[Desktop Entry]\nType=Application\nName=' + m['name'] + '\nExec=/usr/lib/ruxen/apps/' + cible.name + '/' + m['exec'] + '\nIcon=/usr/lib/ruxen/apps/' + cible.name + '/' + m['icon'] + '\nTerminal=false\nCategories=' + m.get('categories', 'Utility;') + '\nMimeType=' + m.get('mime', '') + '\n')
        if args.rpk:
            racine = travail / 'root'
            destination = racine / 'usr/lib/ruxen/apps' / cible.name
            destination.parent.mkdir(parents=True)
            shutil.copytree(app, destination)
            bureau = racine / 'usr/share/applications' / (m['id'] + '.desktop')
            bureau.parent.mkdir(parents=True)
            bureau.write_text(desktop, encoding='utf-8')
            paquet = travail / 'manifest'
            taille = sum(p.stat().st_size for p in racine.rglob('*') if p.is_file())
            paquet.write_text(f"format=rpk-1\nname={m['id']}\nversion={m['version']}\narch={args.arch}\ninstalled_kib={(taille+1023)//1024}\ndescription={m['description']}\n", encoding='utf-8')
            archive = args.sortie / (m['name'] + '.rpk')
            with tarfile.open(archive, 'w:gz', compresslevel=1) as tar:
                tar.add(paquet, arcname='manifest')
                tar.add(racine, arcname='root')
            signer(archive, Path(str(archive) + '.sig'), args.key)
        shutil.move(str(app), cible)
        (args.sortie / (m['id'] + '.desktop')).write_text(desktop, encoding='utf-8')
    print(cible)


if __name__ == '__main__':
    main()
