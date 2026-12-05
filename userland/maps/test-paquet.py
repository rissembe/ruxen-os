#!/usr/bin/env python3
"""Vérifications locales, clé et faux binaire exclusivement temporaires."""
import importlib.util
from pathlib import Path
import subprocess
import tarfile
import tempfile

racine = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('rxapp', racine / 'scripts/build-rxapp.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
with tempfile.TemporaryDirectory() as temporaire:
    t = Path(temporaire)
    cle, public = t / 'cle.pem', t / 'public.pem'
    subprocess.run(['openssl', 'genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:2048', '-out', str(cle)], check=True, capture_output=True)
    subprocess.run(['openssl', 'pkey', '-in', str(cle), '-pubout', '-out', str(public)], check=True, capture_output=True)
    binaire = t / 'programme'
    binaire.write_bytes(b'programme de test uniquement\n')
    subprocess.run(['python3', str(racine / 'scripts/build-rxapp.py'), str(racine / 'userland/maps'), str(binaire), str(t / 'sortie'), '--key', str(cle), '--rpk'], check=True)
    app = t / 'sortie/Cartes.rxapp'
    inventaire = t / 'inventaire'
    inventaire.write_bytes(module.empreintes(app))
    commande = ['openssl', 'dgst', '-sha256', '-verify', str(public), '-signature', str(app / 'SIGNATURE'), str(inventaire)]
    subprocess.run(commande, check=True)
    archive = t / 'sortie/Cartes.rpk'
    subprocess.run(['openssl', 'dgst', '-sha256', '-verify', str(public), '-signature', str(archive) + '.sig', str(archive)], check=True)
    with tarfile.open(archive) as tar:
        noms = tar.getnames()
        assert noms[0] == 'manifest'
        assert 'root/usr/lib/ruxen/apps/Cartes.rxapp/bin/ruxen-maps' in noms
        assert 'root/usr/share/applications/org.ruxen.Cartes.desktop' in noms
        assert tar.extractfile('manifest').read().startswith(b'format=rpk-1\n')
    (app / 'bin/ruxen-maps').write_bytes('altération'.encode())
    inventaire.write_bytes(module.empreintes(app))
    assert subprocess.run(commande, capture_output=True).returncode != 0
    print('RXApp et RPK signés, arborescence et rejet après altération : OK')
