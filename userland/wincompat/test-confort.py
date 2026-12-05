"""Vérifications locales sans Wine, Docker, réseau ou écran."""
import importlib.machinery
import importlib.util
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
loader = importlib.machinery.SourceFileLoader('ruxen_wine', str(HERE/'ruxen-wine'))
spec = importlib.util.spec_from_loader(loader.name, loader)
wine = importlib.util.module_from_spec(spec)
loader.exec_module(wine)

class Launcher(unittest.TestCase):
    def test_architectures_and_prefixes(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory).resolve()
            for machine, expected in [(0xaa64, 'arm64/bin/wine'), (0x8664, 'bin/box64'), (0x14c, 'bin/box64')]:
                file = base / ('test espace é'+str(machine)+'.exe')
                content = bytearray(128)
                content[:2] = b'MZ'
                struct.pack_into('<I', content, 0x3c, 64)
                content[64:68] = b'PE\0\0'
                struct.pack_into('<H', content, 68, machine)
                file.write_bytes(content)
                with patch.object(wine.os, 'getuid', return_value=1000), patch.object(wine.os, 'access', return_value=True), patch.object(wine.sys, 'argv', ['ruxen-wine',str(file)]), patch.dict(os.environ, {'XDG_DATA_HOME':str(base/'data')}), patch.object(wine.subprocess, 'run') as run:
                    run.return_value.returncode = 0
                    self.assertEqual(wine.main(),0)
                    args, kwargs = run.call_args
                    self.assertTrue(args[0][0].endswith(expected))
                    self.assertEqual(args[0][-1],str(file))
                    self.assertTrue(kwargs['env']['WINEPREFIX'].endswith('/prefix'))
                    self.assertEqual(kwargs['cwd'],base)
    def test_invalid_pe(self):
        with tempfile.NamedTemporaryFile() as file, patch.object(wine.os,'getuid',return_value=1000), patch.object(wine.sys,'argv',['ruxen-wine',file.name]), patch.object(wine,'error',return_value=1) as error:
            self.assertEqual(wine.main(),1)
            self.assertIn('invalide',error.call_args.args[0])
    def test_root_refused(self):
        with patch.object(wine.os,'getuid',return_value=0), patch.object(wine.sys,'argv',['ruxen-wine','x.exe']), patch.object(wine,'error',return_value=1):
            self.assertEqual(wine.main(),1)
    def test_missing_engine(self):
        with tempfile.NamedTemporaryFile() as file:
            data=bytearray(128);data[:2]=b'MZ';struct.pack_into('<I',data,60,64);data[64:68]=b'PE\0\0';struct.pack_into('<H',data,68,0xaa64)
            file.write(data);file.flush()
            with patch.object(wine.os,'getuid',return_value=1000),patch.object(wine.sys,'argv',['ruxen-wine',file.name]),patch.object(wine.os,'access',return_value=False),patch.object(wine,'error',return_value=1) as error:
                self.assertEqual(wine.main(),1)
                self.assertIn('Boutique',error.call_args.args[0])

class Light(unittest.TestCase):
    def test_roundtrip(self):
        script=HERE.parents[1]/'initramfs/etc/ruxen-light'
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);bin_dir=root/'bin';bin_dir.mkdir()
            (bin_dir/'id').write_text('#!/bin/sh\necho 1000\n')
            (bin_dir/'getconf').write_text('#!/bin/sh\necho 2\n')
            real_awk=subprocess.check_output(['which','awk'],text=True).strip()
            (bin_dir/'awk').write_text('#!/bin/sh\ncase "$*" in *MemTotal*) echo 2097152;; *MemAvailable*) echo 1048576;; *) exec '+real_awk+' "$@";; esac\n')
            for file in bin_dir.iterdir():file.chmod(0o755)
            config=root/'config';(config/'ruxen').mkdir(parents=True)
            ini=config/'ruxen/desktop.ini'
            original='[Desktop]\neffects-shadows=1\nwelcome-animation=on\nkeep=yes\n[Other]\neffects-shadows=custom\n'
            ini.write_text(original)
            env=dict(os.environ,PATH=str(bin_dir)+':'+os.environ['PATH'],XDG_CONFIG_HOME=str(config))
            def run(mode):return subprocess.check_output(['sh',str(script),mode],env=env,text=True)
            run('auto'); self.assertIn('effects-shadows=0',ini.read_text())
            run('off');text=ini.read_text();self.assertIn('effects-shadows=1',text);self.assertIn('welcome-animation=on',text);self.assertIn('keep=yes',text);self.assertIn('[Other]\neffects-shadows=custom',text)
            run('auto'); self.assertEqual(ini.read_text(),text)
            self.assertIn('enabled=0',run('status'))
            run('on');run('on');run('off');self.assertIn('effects-shadows=1',ini.read_text())
            self.assertNotIn('thumbnails-limit',ini.read_text())

class Package(unittest.TestCase):
    def test_package_and_reject_wrong_architecture(self):
        import shutil
        import json
        import tarfile
        with tempfile.TemporaryDirectory() as directory:
            repo=Path(directory).resolve(); destination=repo/'userland/wincompat';destination.mkdir(parents=True)
            shutil.copy2(HERE/'package.py',destination/'package.py')
            assets=repo/'userland/desktop/config/usr/share'
            for relative in ['applications/ruxen-wine.desktop','icons/hicolor/scalable/apps/ruxen-wine.svg']:
                p=assets/relative;p.parent.mkdir(parents=True,exist_ok=True);p.write_text('fixture')
            shutil.copy2(HERE/'ruxen-wine',destination/'ruxen-wine')
            stage=repo/'stage';base=stage/'usr/lib/ruxen-wincompat'
            for name,machine in [('arm64/bin/wine',183),('x64/bin/wine',62),('bin/box64',183)]:
                file=base/name;file.parent.mkdir(parents=True,exist_ok=True)
                data=bytearray(128);data[:6]=b'\x7fELF\x02\x01';data[18:20]=machine.to_bytes(2,'little');file.write_bytes(data);file.chmod(0o755)
            licenses=base/'licenses';licenses.mkdir()
            for name in ['Wine-LICENSE','box64-LICENSE']: (licenses/name).write_text('fixture de test, aucune distribution')
            (licenses/'SOURCES.json').write_text('{}')
            result=subprocess.run([os.sys.executable,str(destination/'package.py'),str(stage)],capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stderr)
            inventory=json.loads((repo/'build/wincompat/poids.json').read_text())
            archive=repo/'build/wincompat/ruxen-wincompat.rpk'
            self.assertEqual(inventory['archive_bytes'],archive.stat().st_size)
            with tarfile.open(archive) as tar:
                self.assertEqual(tar.getnames()[0],'manifest')
                self.assertIn('root/usr/bin/ruxen-wine',tar.getnames())
            (base/'bin/box64').write_bytes(b'invalide')
            result=subprocess.run([os.sys.executable,str(destination/'package.py'),str(stage)],capture_output=True,text=True)
            self.assertNotEqual(result.returncode,0)

if __name__ == '__main__':
    unittest.main()
