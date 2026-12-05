#!/usr/bin/env python3
"""Contrat shell des réponses : aucun disque, montage, sous-processus privilégié.
Exécute seulement la validation et la persistance des préférences dans un tmpdir.
Ne remplace pas le test Linux/QEMU de l'installateur complet.
"""
from pathlib import Path
import subprocess
import tempfile
import ast
import re

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / 'initramfs/etc/ruxen-install').read_text()
validation = source[source.index('[ "${1:-}" = --install ]'):source.index("grep -q 'ruxen.live=1'")]
helpers = '\n'.join(line for line in source.splitlines()
                    if line.startswith(('valid_id()', 'valid_host()')))
persist = source[source.index('locale_name=${lang%.UTF-8}'):source.index("printf 'Ruxen OS")]
prefix = '''set -eu
fail() { printf '%s\\n' "$*" >&2; exit 1; }
''' + helpers + '\n'
base = ['--install', 'vdb', 'alice', 'maison', '0', '0', '--confirmed', '16777216']
settings = ['fr_FR.UTF-8', 'fr', '', 'Europe/Paris', '0', 'Alice Exemple', 'AE', '0']


def check(args, success=True, save=False):
    with tempfile.TemporaryDirectory(prefix='ruxen-settings-') as tmp:
        tmp = Path(tmp)
        body = prefix + validation
        if save:
            root = tmp / 'root'
            data = tmp / 'data'
            (root / 'etc/ruxen').mkdir(parents=True)
            (root / 'usr/share/zoneinfo/Europe').mkdir(parents=True)
            (root / 'usr/share/zoneinfo/Europe/Paris').touch()
            (data / 'home/alice').mkdir(parents=True)
            # Les seules commandes autorisées par ce harnais sont mkdir et
            # le générateur PNG neutralisé (la partie C n'est pas compilée).
            body += '''
rootdir=$RUXEN_TEST_ROOT datadir=$RUXEN_TEST_DATA configdir=$RUXEN_TEST_ROOT/etc
run() { case "$1" in mkdir) "$@";; /bin/ruxen-setup) :;; *) exit 99;; esac; }
''' + persist
            import os
            env = dict(os.environ, RUXEN_TEST_ROOT=str(root), RUXEN_TEST_DATA=str(data))
        else:
            env = None
        result = subprocess.run(['sh', '-c', body, 'test-settings', *args],
                                capture_output=True, text=True, env=env)
        assert (result.returncode == 0) == success, result.stderr
        if success:
            parsed = subprocess.run(['sh', '-c', prefix + validation + '\nprintf \'%s|%s|%s|%s\\n\' "$lang" "$keyboard_layout" "$keyboard_variant" "$timezone"', 'test-settings', *args], capture_output=True, text=True, check=True).stdout.strip()
            if '--settings' not in args:
                expected = ['fr', 'us', 'de'][int(args[5])]
                assert parsed == f'fr_FR.UTF-8|{expected}||Europe/Paris', parsed
        if save and success:
            assert (root / 'etc/default/locale').read_text() == 'LANG=fr_FR.UTF-8\n'
            assert 'XKBLAYOUT="fr"' in (root / 'etc/default/keyboard').read_text()
            assert 'XKBVARIANT=""' in (root / 'etc/default/keyboard').read_text()
            assert (root / 'etc/timezone').read_text() == 'Europe/Paris\n'
            assert (root / 'etc/localtime').readlink() == Path('/usr/share/zoneinfo/Europe/Paris')
            if '--settings' in args and args[13] == '1':
                assert (root / 'etc/ruxen/autologin').read_text() == 'alice\n'
                assert (root / 'etc/ruxen/autologin').stat().st_mode & 0o777 == 0o600
            else:
                assert not (root / 'etc/ruxen/autologin').exists()
            assert 'profile-first=Alice Exemple' in (data / 'home/alice/.config/ruxen/desktop.ini').read_text() if '--settings' in args else True


for old in range(3):
    args = base.copy()
    args[5] = str(old)
    check(args)
for layout, variant in [('fr', ''), ('fr', 'oss'), ('be', ''), ('ch', 'fr'),
                        ('ca', 'fr'), ('fr', 'bepo'), ('us', ''), ('us', 'intl'),
                        ('gb', ''), ('de', ''), ('es', ''), ('it', ''), ('pt', ''), ('ara', '')]:
    values = settings.copy()
    values[1:3] = [layout, variant]
    check(base + ['--settings'] + values)
check(base + ['--settings'] + settings, save=True)
values = settings.copy()
values[4] = '1'
check(base + ['--settings'] + values, save=True)
for index, value in [(0, 'fake.UTF-8'), (1, '../fr'), (2, 'evil'),
                     (3, '../../etc/passwd'), (4, 'yes'), (5, 'Alice\nroot:x'),
                     (5, 'Alice:root'), (6, '[Desktop]'), (7, '4')]:
    values = settings.copy()
    values[index] = value
    check(base + ['--settings'] + values, success=False)
check(base + ['--settings'] + settings + ['--encrypt', '1'])
check(base + ['--settings'] + settings + ['--encrypt', '0'])
check(base + ['--settings'] + settings + ['--unknown', '1'], success=False)
check(base[:-1], success=False)
args = base.copy()
args[6] = '--no-confirmation'
check(args, success=False)
print('OK : 3 anciens claviers, 14 dispositions, persistance région/profil, autologin et 11 refus sûrs.')

# Vérifie les positions physiques essentielles des tables livrées, sans compiler.
keyboard = (ROOT / 'userland/setup/ruxen-keyboard.h').read_text()
codes = keyboard.split('codes[]={', 1)[1].split('}', 1)[0].split(',')
encoded = keyboard.split('static const unsigned maps', 1)[1].split('=', 1)[1].split(';', 1)[0]
tables = ast.literal_eval(encoded.replace('{', '[').replace('}', ']'))
assert len(tables) == 14 and all(len(row) == len(codes) for table in tables for row in table)
for layout, key, normal, shifted, alt in [
        (0, 'KEY_Q', 'a', 'A', None), (0, 'KEY_2', 'é', '2', '~'),
        (2, 'KEY_Q', 'a', 'A', None), (3, 'KEY_SEMICOLON', 'é', 'ö', None),
        (5, 'KEY_D', 'i', 'I', None), (5, 'KEY_LEFTBRACE', 'z', 'Z', None),
        (6, 'KEY_Q', 'q', 'Q', None), (8, 'KEY_3', '3', '£', None),
        (9, 'KEY_Y', 'z', 'Z', None), (9, 'KEY_Q', 'q', 'Q', '@')]:
    index = codes.index(key)
    assert tables[layout][0][index] == ord(normal), (layout, key)
    assert tables[layout][1][index] == ord(shifted), (layout, key)
    if alt:
        assert tables[layout][2][index] == ord(alt), (layout, key)
print('OK : dimensions des tables et touches essentielles AZERTY, belge, suisse, Bépo, US, UK, allemand.')
