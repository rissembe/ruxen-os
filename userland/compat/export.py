#!/usr/bin/env python3
"""Exporte uniquement des fichiers suivis ; aucune commande .desktop n'est exécutée."""
import configparser
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import sys

root = Path(sys.argv[1])
home = Path.home()
state = home / '.local/share/ruxen/compat-exports.json'
apps = home / '.local/share/applications'
bins = home / '.local/bin'
icons = home / '.local/share/icons/ruxen-debian'
for directory in (state.parent, apps, bins, icons):
    directory.mkdir(parents=True, exist_ok=True)
old = json.loads(state.read_text()) if state.exists() else {}
new = {}


def signature(path):
    if not path.is_file():
        return None
    if path.parent == icons:
        return 'sha256:' + hashlib.sha256(path.read_bytes()).hexdigest()
    return path.read_text(errors='replace')


def install(path, content):
    # Ne jamais écraser un fichier créé par l'utilisateur ou un autre outil.
    if path.exists() and old.get(str(path)) != signature(path):
        return
    path.write_text(content)
    new[str(path)] = content


if '--remove' not in sys.argv:
    for source in sorted((root / 'usr/share/applications').glob('*.desktop')):
        text = source.read_text(errors='replace')
        parser = configparser.ConfigParser(interpolation=None, strict=False)
        parser.optionxform = str
        try:
            parser.read_string(text)
            entry = parser['Desktop Entry']
        except (configparser.Error, KeyError):
            continue
        if entry.get('Type') != 'Application' or entry.get('Hidden') == 'true':
            continue
        # GApplication/DBus doit passer par Exec dans l'espace Debian.
        lines = []
        for line in text.splitlines():
            if line.startswith(('TryExec=', 'DBusActivatable=', 'Path=')):
                continue
            if line.startswith('Exec='):
                line = 'Exec=ruxen-compat run ' + line[5:]
            if line.startswith('Icon='):
                name = line[5:]
                candidates = []
                if name.startswith('/'):
                    candidate = root / name.lstrip('/')
                    if candidate.resolve().is_relative_to(root.resolve()):
                        candidates = [candidate]
                elif '/' not in name:
                    candidates = list((root / 'usr/share/icons').glob('**/' + name + '.*'))
                    candidates += list((root / 'usr/share/pixmaps').glob(name + '.*'))
                candidates = [p for p in candidates if p.suffix in ('.png', '.svg', '.xpm') and p.is_file()]
                if candidates:
                    target = icons / (source.stem + candidates[0].suffix)
                    if not target.exists() or old.get(str(target)) == signature(target):
                        shutil.copyfile(candidates[0], target)
                        new[str(target)] = signature(target)
                        line = 'Icon=' + str(target)
            lines.append(line)
        install(apps / ('debian-' + source.name), '\n'.join(lines) + '\n')
    # Seulement les exécutables appartenant aux paquets effectivement installés.
    status = root / 'var/lib/dpkg/status'
    installed = set()
    if status.exists():
        for paragraph in status.read_text().split('\n\n'):
            if '\nStatus: install ok installed\n' in '\n' + paragraph + '\n':
                match = re.search(r'^Package: (.+)$', paragraph, re.M)
                if match:
                    installed.add(match[1])
    for listing in (root / 'var/lib/dpkg/info').glob('*.list'):
        if listing.stem.split(':')[0] not in installed:
            continue
        for name in listing.read_text().splitlines():
            path = Path(name)
            if str(path.parent) not in ('/usr/bin', '/bin', '/usr/local/bin'):
                continue
            if not re.fullmatch(r'[A-Za-z0-9_+.-]+', path.name):
                continue
            source = root / name.lstrip('/')
            if path.name in ('apt', 'apt-get', 'apt-cache', 'dpkg', 'ruxen-compat'):
                continue
            if source.is_file() and os.access(source, os.X_OK):
                # Les outils natifs Ruxen gardent la priorité.
                if any((Path(p) / path.name).exists() for p in ('/usr/bin', '/bin')):
                    continue
                target = bins / path.name
                install(target, '#!/bin/sh\nexec /usr/bin/ruxen-compat run ' + shlex.quote(name) + ' "$@"\n')
                if str(target) in new:
                    target.chmod(0o755)
for name, content in old.items():
    path = Path(name)
    if name not in new and path.is_file() and signature(path) == content:
        path.unlink()
state.write_text(json.dumps(new, ensure_ascii=False, indent=2))
print(f'{sum(p.endswith(".desktop") for p in new)} applications Debian exportées.')
