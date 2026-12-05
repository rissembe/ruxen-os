"""Assemblage RPK, inventaire exact et vérification des architectures ELF."""
from pathlib import Path
import hashlib
import json
import shutil
import sys
import tarfile

repo = Path(__file__).resolve().parents[2]
stage = Path(sys.argv[1]).resolve(strict=True)
base = stage / 'usr/lib/ruxen-wincompat'
for name, machine in [('arm64/bin/wine', 183), ('x64/bin/wine', 62), ('bin/box64', 183)]:
    path = (base / name).resolve(strict=True)
    if not path.is_relative_to(stage):
        raise SystemExit('Lien sortant du stage : ' + name)
    header = path.read_bytes()[:20]
    if header[:5] != b'\x7fELF\x02' or header[5] != 1 or int.from_bytes(header[18:20], 'little') != machine:
        raise SystemExit('Architecture ELF incorrecte : ' + name)
    if not path.stat().st_mode & 0o111:
        raise SystemExit('Moteur non exécutable : ' + name)
# Ces fichiers doivent contenir les licences ET les références exactes aux sources.
for name in ['Wine-LICENSE', 'box64-LICENSE', 'SOURCES.json']:
    if not (base / 'licenses' / name).is_file():
        raise SystemExit('Licence ou provenance manquante : ' + name)
json.loads((base / 'licenses/SOURCES.json').read_text())
out = repo / 'build/wincompat'
out.mkdir(parents=True, exist_ok=True)
root = out / 'root'
if root.exists():
    shutil.rmtree(root)
shutil.copytree(stage, root, symlinks=True)
for path in root.rglob('*'):
    if path.is_symlink() and (path.readlink().is_absolute() or not path.resolve().is_relative_to(root)):
        raise SystemExit('Lien non autonome : ' + str(path))
for src, dst in [(repo/'userland/wincompat/ruxen-wine',root/'usr/bin/ruxen-wine'),
                 (repo/'userland/desktop/config/usr/share/applications/ruxen-wine.desktop',root/'usr/share/applications/ruxen-wine.desktop'),
                 (repo/'userland/desktop/config/usr/share/icons/hicolor/scalable/apps/ruxen-wine.svg',root/'usr/share/icons/hicolor/scalable/apps/ruxen-wine.svg')]:
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)
(root/'usr/bin/ruxen-wine').chmod(0o755)
files = [p for p in root.rglob('*') if p.is_file() and not p.is_symlink()]
size = sum(p.stat().st_size for p in files)
manifest = out/'manifest'
manifest.write_text('format=rpk-1\nname=ruxen-wincompat\nversion=0.3.0\narch=aarch64\ninstalled_kib='+str((size+1023)//1024)+'\ndescription=Compatibilité Windows expérimentale\n')
archive = out/'ruxen-wincompat.rpk'
with tarfile.open(archive, 'w:gz', compresslevel=6) as tar:
    tar.add(manifest, arcname='manifest')
    tar.add(root, arcname='root')
inventory = {'installed_bytes':size, 'archive_bytes':archive.stat().st_size,
             'sha256':hashlib.sha256(archive.read_bytes()).hexdigest(),
             'files':{str(p.relative_to(root)):p.stat().st_size for p in files}}
(out/'poids.json').write_text(json.dumps(inventory, ensure_ascii=False, indent=2)+'\n')
print(json.dumps({k:v for k,v in inventory.items() if k != 'files'}, ensure_ascii=False))
