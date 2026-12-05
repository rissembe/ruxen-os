#!/usr/bin/env python3
"""Publie les RPK optionnels signés dans www/packages (aucun transfert réseau)."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import tarfile


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('source', type=Path)
    p.add_argument('--key', type=Path, required=True)
    p.add_argument('--url', required=True)
    p.add_argument('--output', type=Path, required=True)
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    lines = []
    for archive in sorted(args.source.glob('*.rpk')):
        signature = Path(str(archive) + '.sig')
        subprocess.run(['openssl', 'dgst', '-sha256', '-verify', str(args.key), '-signature', str(signature), str(archive)], check=True)
        with tarfile.open(archive, 'r:gz') as package:
            member = package.getmember('manifest')
            if not member.isfile() or member.size > 16384:
                raise ValueError('Manifeste RPK invalide')
            fields = dict(line.split('=', 1) for line in package.extractfile(member).read().decode().splitlines() if '=' in line)
        name, version = fields.get('name', ''), fields.get('version', '')
        if not re.fullmatch(r'[a-z0-9-]+', name) or not re.fullmatch(r'[a-zA-Z0-9.+_-]+', version):
            raise ValueError('Identité du paquet invalide')
        if name in ('ruxen-runtime', 'ruxen-applications', 'ruxen-desktop'):
            continue
        digest = hashlib.sha256()
        with archive.open('rb') as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b''): digest.update(block)
        dest = args.output / f'{name}-{version}.rpk'
        if dest.exists():
            existing = hashlib.sha256()
            with dest.open('rb') as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b''): existing.update(block)
            if existing.digest() != digest.digest(): raise ValueError('Version de paquet déjà publiée avec un autre contenu')
        else:
            shutil.copyfile(archive, str(dest) + '.new')
            Path(str(dest) + '.new').replace(dest)
        shutil.copyfile(signature, str(dest) + '.sig')
        lines.append(f'{name}|{version}|{digest.hexdigest()}|{args.url.rstrip("/")}/packages/{dest.name}')
    (args.output / 'index.new').write_text('\n'.join(lines) + ('\n' if lines else ''))


if __name__ == '__main__':
    main()
