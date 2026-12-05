#!/usr/bin/env python3
"""Recette A/B dans QEMU. Ne touche que des images temporaires.

--self-test : contrôles locaux sans QEMU ni privilèges.
--qemu --version-n VERSION --version-next VERSION : installer N depuis images/os.img,
publier build/update/N+1, appliquer, vérifier compte et fichiers, revenir à N,
puis provoquer trois échecs de N+1 et vérifier le retour automatique.
Le live doit fournir un shell root de test, le nouveau format et les dépendances.
La session doit confirmer mark-success, et le compte de test est en autologin.
Le test de chiffrement (phrase correcte/incorrecte, clavier) reste une recette
séparée, à exécuter avec le clavier graphique : aucune phrase dans les journaux.
"""
import argparse
import functools
import sys
sys.dont_write_bytecode = True
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import secrets
import shlex
import shutil
import socket
import subprocess
import tempfile
import threading
import time
import urllib.request

ROOT = Path(__file__).resolve().parent.parent


def run(*args, **kwargs):
    return subprocess.run(args, check=True, text=True, capture_output=True, **kwargs)


def self_test():
    """Teste publication, signatures, transport Range et plan disque sans montage."""
    import ast
    for name in ('server/serve.py', 'server/manifest.py', 'server/publish-packages.py', 'server/r2-plan.py', 'scripts/test-update.py', 'scripts/test-setup.py'):
        ast.parse((ROOT / name).read_text(), filename=name)
    for name in ('initramfs/etc/ruxen-update', 'initramfs/etc/ruxen-install',
                 'initramfs/etc/ruxen-updates', 'initramfs/etc/ruxen-autoinstall', 'initramfs/etc/ruxen-pkg'):
        run('sh', '-n', str(ROOT / name))
    for name in ('scripts/build-update.sh', 'server/publish.sh'):
        run('bash', '-n', str(ROOT / name))
    with tempfile.TemporaryDirectory(prefix='ruxen-update-local-') as name:
        tmp = Path(name)
        image = tmp / 'ruxen-0.3.1.img'
        image.write_bytes(secrets.token_bytes(128 * 1024))
        notes = tmp / 'notes'
        notes.write_text('Un bureau plus fluide.\nVos fichiers restent à leur place.\nDes démarrages plus rapides.\n')
        manifest = tmp / 'latest.json'
        run('python3', str(ROOT / 'server/manifest.py'), str(image), '--version', '0.3.1',
            '--title', 'Ruxen — Plus fluide au quotidien', '--url', 'https://exemple.test/image.img',
            '--notes-url', 'https://exemple.test/notes', '--highlights', str(notes), '--output', str(manifest))
        meta = json.loads(manifest.read_text())
        assert meta['sha256'] == hashlib.sha256(image.read_bytes()).hexdigest()
        assert meta['size'] == image.stat().st_size
        key, public, sig = tmp / 'key.pem', tmp / 'public.pem', tmp / 'latest.sig'
        run('openssl', 'genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:2048', '-out', str(key))
        run('openssl', 'pkey', '-in', str(key), '-pubout', '-out', str(public))
        run('openssl', 'dgst', '-sha256', '-sign', str(key), '-out', str(sig), str(manifest))
        run('openssl', 'dgst', '-sha256', '-verify', str(public), '-signature', str(sig), str(manifest))
        manifest.write_text(manifest.read_text() + ' ')
        bad = subprocess.run(['openssl', 'dgst', '-sha256', '-verify', str(public), '-signature', str(sig), str(manifest)], capture_output=True)
        assert bad.returncode != 0, 'Un manifeste altéré doit être refusé'
        # Publication réelle dans une copie temporaire de l'arborescence.
        fixture = tmp / 'publication'
        (fixture / 'server').mkdir(parents=True)
        (fixture / 'build/update').mkdir(parents=True)
        for name in ('manifest.py', 'publish.sh', 'publish-packages.py'):
            shutil.copyfile(ROOT / 'server' / name, fixture / 'server' / name)
        artifact = fixture / 'build/update' / image.name
        shutil.copyfile(image, artifact)
        run('openssl', 'dgst', '-sha256', '-sign', str(key), '-out', str(artifact)+'.sig', str(artifact))
        fixture_manifest = fixture / 'build/update/latest.json'
        fixture_manifest.write_text(json.dumps(meta))
        run('openssl', 'dgst', '-sha256', '-sign', str(key), '-out', str(fixture_manifest)+'.sig', str(fixture_manifest))
        import tarfile
        import io
        packages = tmp / 'packages'; packages.mkdir()
        package = packages / 'ruxen-outil.rpk'
        with tarfile.open(package, 'w:gz') as archive:
            data = b'format=rpk-1\nname=ruxen-outil\nversion=1.0\n'
            member = tarfile.TarInfo('manifest'); member.size = len(data)
            archive.addfile(member, io.BytesIO(data))
        run('openssl', 'dgst', '-sha256', '-sign', str(key), '-out', str(package)+'.sig', str(package))
        env = dict(os.environ, RUXEN_SIGNING_KEY=str(key), RUXEN_UPDATE_URL='http://10.0.2.2:8765', RUXEN_PUBLISH_PACKAGES=str(packages))
        run('bash', str(fixture / 'server/publish.sh'), 'stable', env=env)
        published = fixture / 'server/www/channels/stable/latest.json'
        run('openssl', 'dgst', '-sha256', '-verify', str(public), '-signature', str(published)+'.sig', str(published))
        assert json.loads(published.read_text())['url'].startswith('http://10.0.2.2:8765/images/')
        assert not list((fixture / 'server/www').rglob('*.pem'))
        index = fixture / 'server/www/packages/index'
        run('openssl', 'dgst', '-sha256', '-verify', str(public), '-signature', str(index)+'.sig', str(index))
        assert index.read_text().startswith('ruxen-outil|1.0|')
        script = (ROOT / 'initramfs/etc/ruxen-update').read_text()
        # Exécuter le vrai producteur de state/sélecteur/grubenv dans tmp.
        esp = tmp / 'esp'; (esp / 'ruxen').mkdir(parents=True)
        write_boot = script[script.index('write_boot() {'):script.index('part() {', script.index('write_boot() {'))]
        for active, previous, pending in [('B', 'A', '1'), ('A', 'B', '0')]:
            run('sh', '-c', 'set -eu; esp=' + shlex.quote(str(esp)) + '; sync() { :; };\n' + write_boot + '\nwrite_boot ' + active + ' ' + previous + ' ' + pending)
            env_block = (esp / 'ruxen/attempts.env').read_bytes()
            assert len(env_block) == 1024 and env_block.startswith(b'# GRUB Environment Block\n')
            assert ('ruxen_trial=' + (active if pending == '1' else '') + '\n').encode() in env_block
            assert (esp / 'ruxen/slot.cfg').read_text() == 'set ruxen_slot=' + active + '\n'
            assert 'pending=' + pending in (esp / 'ruxen/state').read_text()
        schema = script.split("jq -e '", 1)[1].split("' \"$base/latest.json\"", 1)[0]
        run('jq', '-e', schema, input=json.dumps(meta))
        for field, value in [('title', 'Titre\nstate=ready'), ('size', -1), ('sha256', 'incorrect'), ('version', '../bad')]:
            invalid = dict(meta, **{field: value})
            assert subprocess.run(['jq', '-e', schema], input=json.dumps(invalid), text=True, capture_output=True).returncode != 0
        spec = importlib.util.spec_from_file_location('ruxen_server', ROOT / 'server/serve.py')
        module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
        # Exercer les réponses HTTP en mémoire : le sandbox interdit bind().
        import io
        from email.message import Message
        def handler(path, byte_range=None):
            h = module.Handler.__new__(module.Handler)
            h.directory = str(tmp); h.path = path; h.headers = Message()
            if byte_range: h.headers['Range'] = byte_range
            h.wfile = io.BytesIO(); h.request_version = 'HTTP/1.1'
            h.command = 'GET'; h.requestline = 'GET ' + path + ' HTTP/1.1'
            h.log_request = lambda *a: None
            h.log_error = lambda *a: None
            return h
        h = handler('/' + image.name, 'bytes=4096-')
        stream = h.send_head()
        assert stream.read() == image.read_bytes()[4096:]; stream.close()
        assert b'206 Partial Content' in h.wfile.getvalue()
        h = handler('/' + image.name, 'bytes=99999999-')
        assert h.send_head() is None and b'416' in h.wfile.getvalue()
        (tmp / 'outside').symlink_to('/etc/passwd')
        h = handler('/outside')
        assert h.send_head() is None and b'404' in h.wfile.getvalue()
        # Le backend ne crée aucune table GPT en mode --dry-run.
        for gib, accepted in [(12, False), (20, True)]:
            disk = tmp / f'disk-{gib}.img'
            with disk.open('wb') as stream: stream.truncate(gib * 1024**3)
            before = disk.stat().st_size
            # Sur macOS /run n'existe pas : rediriger uniquement le journal
            # d'une copie de test, jamais les commandes destructives du backend.
            dry = tmp / 'install'
            dry.write_text((ROOT / 'initramfs/etc/ruxen-install').read_text().replace('log=/run/install.log', 'log=' + shlex.quote(str(tmp / 'install.log'))))
            result = subprocess.run(['sh', str(dry), '--dry-run', str(disk)], text=True, capture_output=True)
            assert (result.returncode == 0) == accepted, result.stderr + result.stdout
            assert disk.stat().st_size == before
            with disk.open('rb') as stream: assert stream.read(1024) == bytes(1024)
    print('Vérifié : syntaxes, manifeste, signatures et rejet d’altération, publication locale signée, blocs GRUB de 1024 octets, réponses HTTP Range en mémoire, lien extérieur refusé, plans 12/20 Gio sans écriture.')


class VM:
    def __init__(self, directory, firmware, drives, share=None):
        self.directory = directory
        serial = directory / 'serial.sock'
        serial.unlink(missing_ok=True)
        vars_file = directory / ('vars-' + secrets.token_hex(4))
        with vars_file.open('wb') as stream: stream.truncate(64 * 1024**2)
        argv = ['qemu-system-aarch64', '-machine', 'virt,accel=hvf', '-cpu', 'host', '-m', '2G',
                '-display', 'none', '-monitor', 'none', '-serial', f'unix:{serial},server=on,wait=off',
                '-drive', f'if=pflash,format=raw,readonly=on,file={firmware}',
                '-drive', f'if=pflash,format=raw,file={vars_file}',
                '-netdev', 'user,id=net0', '-device', 'virtio-net-pci,netdev=net0',
                '-device', 'virtio-gpu-pci', '-device', 'qemu-xhci', '-device', 'usb-kbd']
        for index, disk in enumerate(drives):
            argv += ['-drive', f'if=none,id=d{index},format=raw,file={disk}', '-device', f'virtio-blk-pci,drive=d{index}']
        if share:
            argv += ['-virtfs', f'local,path={share},security_model=none,mount_tag=ruxen-test,readonly=on']
        self.proc = subprocess.Popen(argv, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        deadline = time.monotonic() + 15
        while not serial.exists():
            if self.proc.poll() is not None or time.monotonic() > deadline:
                self.proc.terminate()
                try: self.proc.wait(timeout=5)
                except subprocess.TimeoutExpired: self.proc.kill(); self.proc.wait()
                raise RuntimeError('QEMU indisponible : ' + self.proc.stderr.read().decode(errors='replace'))
            time.sleep(.1)
        self.socket = socket.socket(socket.AF_UNIX); self.socket.connect(str(serial)); self.socket.settimeout(.5)
        self.buffer = ''

    def until(self, text, timeout=180):
        deadline = time.monotonic() + timeout
        while text not in self.buffer:
            if time.monotonic() > deadline: raise RuntimeError('Délai dépassé : ' + text)
            try:
                block = self.socket.recv(65536)
                if not block: raise RuntimeError('Console fermée')
                self.buffer += block.decode(errors='replace').replace('\r', '')
            except socket.timeout:
                continue
        offset = self.buffer.index(text) + len(text)
        answer, self.buffer = self.buffer[:offset], self.buffer[offset:]
        return answer

    def send(self, value): self.socket.sendall((value + '\n').encode())

    def command(self, value, timeout=120):
        marker = secrets.token_hex(12)
        self.send(value + "; printf '\\n%s:%s\\n' '" + marker + "' \"$?\"")
        output = self.until('\n' + marker + ':', timeout)
        status = self.until('\n').strip()
        if status != '0': raise RuntimeError('Commande invitée échouée : ' + value)
        return output

    def login(self, password):
        self.until('login:', 240); self.send('testuser'); self.until('Password:'); self.send(password)
        self.command('id | grep -q "uid=1000"')

    def close(self):
        self.socket.close(); self.proc.terminate()
        try: self.proc.wait(timeout=10)
        except subprocess.TimeoutExpired: self.proc.kill(); self.proc.wait()
        self.proc.stderr.close()


def qemu_test(args):
    if not args.version_n or not args.version_next or args.version_n == args.version_next:
        raise SystemExit('Deux versions distinctes sont requises.')
    if any(not re.fullmatch(r'[0-9]+[.][0-9]+[.][0-9]+', v) for v in (args.version_n, args.version_next)):
        raise SystemExit('Versions invalides.')
    if not os.environ.get('RUXEN_SIGNING_KEY'):
        raise SystemExit('Définir RUXEN_SIGNING_KEY pour publier N+1.')
    for command in ('qemu-system-aarch64', 'mcopy'):
        if not shutil.which(command): raise SystemExit('Outil absent : ' + command)
    password = secrets.token_hex(16)
    with tempfile.TemporaryDirectory(prefix='ruxen-update-qemu-') as directory:
        tmp = Path(directory); live, target = tmp / 'live.img', tmp / 'target.img'
        shutil.copyfile(ROOT / 'images/os.img', live)
        with target.open('wb') as stream: stream.truncate(20 * 1024**3)
        cfg = tmp / 'grub.cfg'
        cfg.write_text("set timeout=0\nmenuentry 'Test Ruxen' {\nlinux /Image console=ttyAMA0 root=/dev/vda2 ro init=/init ruxen.live=1 ruxen.autoinstall=1 mac80211_hwsim.radios=0\n}\n")
        run('mcopy', '-o', '-i', str(live) + '@@1048576', str(cfg), '::/boot/grub/grub.cfg')
        answers = tmp / 'answers'
        answers.write_text(f'disk=vdb\nuser=testuser\nhost=ruxen-test\nlocale=1\nkeyboard=1\npassword={password}\nconfirmed=yes\nlang=en_US.UTF-8\nkeyboard_layout=us\nautologin=1\n')
        answers.chmod(0o600)
        vm = VM(tmp, args.firmware, [live, target], tmp)
        try:
            vm.until('STEP 7 Installation terminée', 900)
            answers.unlink()
            vm.command("mkdir -p /run/update-target; mount /dev/vdb4 /run/update-target")
            # Uniquement cette cible temporaire : configuration du serveur de test.
            vm.command("mkdir -p /run/update-target/system/etc/upper/ruxen /run/update-target/system/etc/upper/services.d; touch /run/update-target/system/update-dev; printf 'channel=http://10.0.2.2:8765\\nbranch=stable\\n' > /run/update-target/system/etc/upper/ruxen/update.conf")
            # Service d’injection : provoque l’échec uniquement pour N+1 sur cette image.
            fault_command = f"if [ -f /data/home/testuser/fail-boot ] && grep -Fq '{args.version_next}' /etc/os-release; then reboot; sleep 60; fi"
            fault = 'exec=/bin/sh -c ' + shlex.quote(fault_command) + '\noneshot=yes\n'
            vm.command('printf %s ' + shlex.quote(fault) + ' > /run/update-target/system/etc/upper/services.d/01-update-test.svc; sync; umount /run/update-target')
        finally: vm.close(); answers.unlink(missing_ok=True)
        env = dict(os.environ, RUXEN_UPDATE_URL='http://10.0.2.2:8765')
        run('bash', str(ROOT / 'server/publish.sh'), 'stable', env=env, cwd=ROOT)
        meta = json.loads((ROOT / 'server/www/channels/stable/latest.json').read_text())
        assert meta['version'] == args.version_next
        server = subprocess.Popen(['python3', str(ROOT / 'server/serve.py'), '--port', '8765'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            time.sleep(.5)
            if server.poll() is not None: raise RuntimeError('Port 8765 indisponible')
            for round_number in range(2):
                vm = VM(tmp, args.firmware, [target])
                try:
                    vm.login(password)
                    vm.command('grep -q ' + shlex.quote(args.version_n) + ' /etc/os-release')
                    if round_number == 0:
                        vm.command("printf 'Mes fichiers restent ici\\n' > ~/preuve-update; sha256sum ~/preuve-update > ~/preuve-update.sha256; cp /etc/passwd ~/passwd-avant")
                    else: vm.command('touch ~/fail-boot')
                    # La commande demandée par le brief, y compris le redémarrage.
                    vm.send('sudo ruxen-update --yes')
                    if round_number == 1:
                        vm.until('Retour automatique à la version précédente.', 900)
                    vm.login(password)
                    expected = args.version_next if round_number == 0 else args.version_n
                    vm.command('grep -q ' + shlex.quote(expected) + ' /etc/os-release && sha256sum -c ~/preuve-update.sha256 && cmp /etc/passwd ~/passwd-avant')
                    vm.command("/bin/sh -c 'for n in 1 2 3 4 5 6 7 8 9 10; do ruxen-admin update status | grep -q pending=0 && exit 0; sleep 1; done; exit 1'")
                    if round_number == 0:
                        vm.command('ruxen-admin update rollback')
                        vm.send('ruxen-admin update reboot now')
                        vm.login(password)
                        vm.command('grep -q ' + shlex.quote(args.version_n) + ' /etc/os-release')
                finally: vm.close()
        finally:
            server.terminate(); server.wait(timeout=10)
    print('Vérifié dans QEMU : N → N+1, compte et fichiers conservés, puis trois échecs et retour automatique à N.')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--self-test', action='store_true')
    mode.add_argument('--qemu', action='store_true')
    parser.add_argument('--version-n')
    parser.add_argument('--version-next')
    parser.add_argument('--firmware', type=Path, default=Path('/opt/homebrew/share/qemu/edk2-aarch64-code.fd'))
    args = parser.parse_args()
    if args.self_test: self_test()
    else: qemu_test(args)


if __name__ == '__main__':
    main()
