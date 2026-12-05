#!/usr/bin/env python3
"""Recette locale de l'export : aucune installation ni commande Debian exécutée."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

EXPORT = Path(__file__).with_name('export.py')


class Export(unittest.TestCase):
    def test_cycle_et_protection(self):
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            home, root = base / 'home', base / 'root'
            apps = root / 'usr/share/applications'
            info = root / 'var/lib/dpkg/info'
            for path in (home, apps, info, root / 'usr/bin'):
                path.mkdir(parents=True, exist_ok=True)
            (apps / 'essai.desktop').write_text('[Desktop Entry]\nType=Application\nName=Essai\nExec=essai %U\nDBusActivatable=true\nTryExec=essai\n[Desktop Action Autre]\nExec=essai --autre %f\n')
            (root / 'usr/bin/ruxen-essai-compat').write_text('#!/bin/sh\nexit 0\n')
            (root / 'usr/bin/ruxen-essai-compat').chmod(0o755)
            (info / 'essai.list').write_text('/usr/bin/ruxen-essai-compat\n')
            (root / 'var/lib/dpkg/status').write_text('Package: essai\nStatus: install ok installed\n')
            env = dict(os.environ, HOME=str(home))

            def run(*args):
                subprocess.run([sys.executable, str(EXPORT), str(root), *args], env=env, check=True, capture_output=True)

            run()
            desktop = home / '.local/share/applications/debian-essai.desktop'
            wrapper = home / '.local/bin/ruxen-essai-compat'
            self.assertIn('Exec=ruxen-compat run essai %U', desktop.read_text())
            self.assertIn('Exec=ruxen-compat run essai --autre %f', desktop.read_text())
            self.assertNotIn('DBusActivatable=', desktop.read_text())
            self.assertTrue(os.access(wrapper, os.X_OK))
            run()  # Export idempotent.
            self.assertEqual(len(json.loads((home / '.local/share/ruxen/compat-exports.json').read_text())), 2)
            desktop.write_text('modification personnelle\n')
            run('--remove')
            self.assertEqual(desktop.read_text(), 'modification personnelle\n')
            self.assertFalse(wrapper.exists())
            desktop.unlink()
            run()
            (apps / 'essai.desktop').unlink()
            (info / 'essai.list').unlink()
            run()
            self.assertFalse(desktop.exists())
            self.assertFalse(wrapper.exists())


if __name__ == '__main__':
    unittest.main()
