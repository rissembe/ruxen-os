"""Build Ruxen's own package format: a manifest and a root/ payload."""
from pathlib import Path
import tarfile,sys
out=Path('/out/packages');out.mkdir(parents=True,exist_ok=True)
total=0
for name,source,description in [('ruxen-runtime','/payload','Bibliothèques et services graphiques'),('ruxen-applications','/applications','Navigateur, bureautique et multimédia'),('ruxen-desktop','/desktop','Bureau et applications Ruxen'),('ruxen-dev','/devtools','Outils de développement optionnels')]:
    if sys.argv[1:] and name not in sys.argv[1:]: continue
    root=Path(source)
    seen={(p.stat().st_dev,p.stat().st_ino):p.stat().st_size for p in root.rglob('*') if p.is_file() and not p.is_symlink()}
    kib=sum(seen.values())//1024  # liens physiques comptés une fois
    total+=kib
    manifest=out/(name+'.manifest')
    manifest.write_text('format=rpk-1\nname='+name+'\nversion=0.3.0\narch=aarch64\ninstalled_kib='+str(kib)+'\ndescription='+description+'\n')
    with tarfile.open(out/(name+'.rpk'),'w:gz',compresslevel=1) as archive:
        archive.add(manifest,arcname='manifest',recursive=False)
        archive.add(root,arcname='root')
total=sum(int(line.split('=',1)[1]) for p in out.glob('*.manifest') for line in p.read_text().splitlines() if line.startswith('installed_kib='))
Path('/out/unpacked-kib').write_text(str(total)+'\n')
