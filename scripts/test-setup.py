#!/usr/bin/env python3
"""Vérifie l'affichage et le clavier du wizard, sans lancer d'installation."""
import os
import json
import re
import secrets
import string
import sys
from pathlib import Path
import socket
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'build' / 'setup-test'
FULL_INSTALL = sys.argv[1:] == ['--install']
if sys.argv[1:] and not FULL_INSTALL:
    raise SystemExit('Usage : python3 scripts/test-setup.py [--install]')
OUT.mkdir(parents=True, exist_ok=True)
for name in ('language.ppm', 'selection.ppm', 'keyboard.ppm'):
    (OUT / name).unlink(missing_ok=True)


def wait_for(predicate, timeout=60):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if predicate():
            return
        if proc.poll() is not None:
            raise RuntimeError('QEMU a quitté ; consulter ' + str(OUT / 'serial.log'))
        time.sleep(.1)
    raise RuntimeError('Délai dépassé ; consulter ' + str(OUT / 'serial.log'))


with tempfile.TemporaryDirectory(prefix='ruxen-setup-') as tmp:
    monitor = str(Path(tmp) / 'monitor.sock')
    env = dict(os.environ, RUXEN_GUI='headless', RUXEN_MON=monitor, RUXEN_INSTALL_TEST='1',
               RUXEN_QMP=str(Path(tmp) / 'qmp.sock'))
    with (OUT / 'serial.log').open('w') as log:
        proc = subprocess.Popen([str(ROOT / 'scripts/run-installer.sh')],
                                stdin=subprocess.PIPE, stdout=log, stderr=log, env=env,
                                start_new_session=True)
        try:
            wait_for(lambda: Path(monitor).exists())
            serial = lambda: (OUT / 'serial.log').read_text(errors='replace')
            wait_for(lambda: 'ruxen#' in serial())
            # La console reste réservée au shell ; le clavier USB pilote le wizard.
            for _ in range(60):
                proc.stdin.write(b'test -p /run/ruxen-setup-input && echo RUXEN_READY\n')
                proc.stdin.flush()
                time.sleep(.5)
                if '\nRUXEN_READY\n' in serial():
                    break
            else:
                raise RuntimeError('Le wizard ne crée pas son FIFO')
            with socket.socket(socket.AF_UNIX) as conn:
                conn.settimeout(5)
                conn.connect(monitor)

                def response():
                    data = b''
                    while not data.endswith(b'(qemu) '):
                        block = conn.recv(4096)
                        if not block:
                            raise RuntimeError('Moniteur QEMU fermé')
                        data += block
                    return data

                response()

                def command(value):
                    conn.sendall((value + '\n').encode())
                    answer = response()
                    if b'Error' in answer:
                        raise RuntimeError(answer.decode(errors='replace'))

                time.sleep(.3)
                before = OUT / 'language.ppm'
                after = OUT / 'selection.ppm'
                command('screendump ' + str(before))
                command('sendkey down')
                time.sleep(.3)
                command('screendump ' + str(after))
                wait_for(lambda: after.exists(), 5)
                if before.read_bytes() == after.read_bytes():
                    raise RuntimeError('Le clavier USB ne modifie pas l’écran')
                # Avance au clavier puis demande les mesures du rendu réel.
                command('sendkey ret')
                time.sleep(.3)
                command('screendump ' + str(OUT / 'keyboard.ppm'))
                for i in range(30):
                    command('sendkey ' + ('down' if i % 2 == 0 else 'up'))
                    time.sleep(.15)
                with socket.socket(socket.AF_UNIX) as qmp:
                    qmp.settimeout(5)
                    qmp.connect(env['RUXEN_QMP'])
                    stream = qmp.makefile('rwb', buffering=0)
                    json.loads(stream.readline())

                    def request(name, arguments=None):
                        stream.write((json.dumps({'execute': name, 'arguments': arguments or {}}) + '\n').encode())
                        while True:
                            reply = json.loads(stream.readline())
                            if 'error' in reply:
                                raise RuntimeError(str(reply['error']))
                            if 'return' in reply:
                                return reply['return']

                    request('qmp_capabilities')

                    def click(x, y):
                        request('input-send-event', {'events': [
                            {'type': 'abs', 'data': {'axis': 'x', 'value': round(x * 32767 / 799)}},
                            {'type': 'abs', 'data': {'axis': 'y', 'value': round(y * 32767 / 599)}}]})
                        time.sleep(.1)
                        for down in (True, False):
                            request('input-send-event', {'events': [
                                {'type': 'btn', 'data': {'down': down, 'button': 'left'}}]})
                            time.sleep(.1)

                    replies = [0]

                    def guest(value):
                        replies[0] += 1
                        marker = 'RUXEN_REPLY_%d' % replies[0]
                        offset = len(serial())
                        proc.stdin.write((value + '; echo ' + marker + '\n').encode())
                        proc.stdin.flush()
                        wait_for(lambda: '\n' + marker + '\n' in serial()[offset:], 10)
                        return serial()[offset:]

                    def state():
                        return guest('cat /run/ruxen-setup-state')

                    # QWERTY, puis boutons à la souris : seules les deux cibles sont listées.
                    click(400, 180)
                    click(660, 560)
                    current = state()
                    assert 'screen=9' in current or 'screen=10' in current, 'Réseau ou fuseau absent'
                    if 'screen=9' in current:
                        command('screendump ' + str(OUT / 'network.ppm'))
                        click(660, 560)  # Passer, disponible même pendant le scan
                    assert 'screen=10' in state(), 'Étape fuseau absente'
                    command('screendump ' + str(OUT / 'timezone.ppm'))
                    click(660, 560)
                    initial_state = state()
                    assert 'screen=2' in initial_state and 'disks=2' in initial_state and 'selection=-1' in initial_state
                    command('screendump ' + str(OUT / 'disks.ppm'))
                    scan = guest('if /bin/ruxen-disk-check --check vda >/dev/null 2>&1; then echo LIVE_BAD; else echo LIVE_PROTECTED; fi; /bin/ruxen-disk-check --check vdb; /bin/ruxen-disk-check --check vdc')
                    assert '\nLIVE_PROTECTED\n' in scan and '\nvdb ' in scan and '\nvdc ' in scan
                    click(660, 560)
                    assert 'screen=2' in state(), 'Un disque doit être choisi explicitement'
                    click(650, 138)  # Actualiser
                    assert 'screen=2' in state() and 'disks=2' in state()
                    # Sélection explicite de la seconde cible : vdc, au moins 14 Gio.
                    click(400, 230)
                    click(660, 560)
                    assert 'screen=3' in state() and 'target=vdc' in state()
                    command('screendump ' + str(OUT / 'account.ppm'))
                    if FULL_INSTALL:
                        # Événements clavier : aucun secret ne passe par la console série.
                        secret = ''.join(secrets.choice(string.ascii_lowercase) for _ in range(16))

                        def type_keys(value):
                            for char in value:
                                key = 'tab' if char == '\t' else 'backspace' if char == '\b' else char
                                for down in (True, False):
                                    request('input-send-event', {'events': [
                                        {'type': 'key', 'data': {'down': down, 'key': {'type': 'qcode', 'data': key}}}]})
                                time.sleep(.02)
                            time.sleep(.1)

                        type_keys('guitest\t\t' + '\b' * 5 + 'ruxengui\t' + secret + '\t' + secret)
                        click(660, 560)
                        command('screendump ' + str(OUT / 'account-filled.ppm'))
                        assert 'screen=11' in state(), 'Option de chiffrement absente'
                        command('screendump ' + str(OUT / 'encryption.ppm'))
                        click(660, 560)  # Sans chiffrement pour cette recette de base
                        assert 'screen=4' in state(), 'Résumé non atteint'
                        command('screendump ' + str(OUT / 'summary.ppm'))
                        # Sans confirmation explicite, Installer ne démarre rien.
                        click(660, 560)
                        assert 'screen=4' in state(), 'Effacement lancé sans confirmation'
                        click(400, 375)  # Case de confirmation de l'effacement
                        click(660, 560)
                        def completed():
                            value = state()
                            if 'screen=8' in value:
                                command('screendump ' + str(OUT / 'failed.ppm'))
                                print(guest('tail -n 35 /data/log/install.log'), flush=True)
                                raise RuntimeError('Échec de l’installation ; capture failed.ppm')
                            return 'screen=7' in value
                        wait_for(completed, 600)
                        command('screendump ' + str(OUT / 'installed.ppm'))
                        target_match = re.search(r'Cible de test : (.+) \(vdb\)', serial())
                        spare_match = re.search(r'Seconde cible de test : (.+) \(vdc\)', serial())
                        with Path(target_match[1]).open('rb') as first:
                            assert first.read(1024) == bytes(1024), 'La cible non choisie a été modifiée'
                        with Path(spare_match[1]).open('rb') as selected:
                            selected.seek(512)
                            assert selected.read(8) == b'EFI PART', 'La cible choisie manque sa GPT'
                        print('OK : installation graphique confirmée sur vdc ; vdb intact et live refusé.')
                proc.stdin.write(b'cat /run/ruxen-setup-perf.log; cat /data/log/boot.log; head -n 5 /proc/meminfo; echo RUXEN_DIAG_END\n')
                proc.stdin.flush()
                wait_for(lambda: '\nRUXEN_DIAG_END\n' in serial(), 10)
            times = [float(value) for frame, value in re.findall(
                r'frame=(\d+)[^\n]*total_ms=([\d.]+)', serial()) if int(frame) > 0]
            if len(times) < 30:
                raise RuntimeError('Moins de 30 interactions rendues')
            times.sort()
            metrics = {'samples': len(times), 'mean_ms': sum(times) / len(times),
                       'p95_ms': times[int(.95 * (len(times) - 1))], 'max_ms': max(times)}
            (OUT / 'metrics.json').write_text(json.dumps(metrics, indent=2) + '\n')
            print('OK : clavier, souris, recherche des disques, actualisation et sélection de vdc vérifiés.')
            print('Rendu et copie framebuffer : ' + json.dumps(metrics))
            print('Captures et mesures : ' + str(OUT))
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGTERM)
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
