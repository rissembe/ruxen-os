#!/usr/bin/env python3
"""Install on a NEW regular qcow2 file and boot it alone. Never accepts a device."""
import argparse
import json
import os
import re
import secrets
import selectors
import shutil
import socket
import stat
import subprocess as sp
import tempfile
import time
from pathlib import Path

os.umask(0o077)
ROOT = Path(__file__).resolve().parents[1]
LIVE = ROOT / "images/os.img"
FW = Path(os.environ.get("RUXEN_X86_OVMF_DIR", "/opt/homebrew/share/qemu"))
# QCOW2 uses the detected disk geometry without claiming that much host space.
GEOMETRY_BYTES = 250059350016
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--reuse", type=Path, help="Reprendre seulement les démarrages du disque virtuel.")
parser.add_argument("--short-test-password", action="store_true",
                    help="Mot de passe provisoire de six lettres pour un essai local, jamais pour la production.")
args = parser.parse_args()
password_length = 6 if args.short_test_password else 24
if args.reuse:
    supplied = args.reuse
    if supplied.is_symlink() or supplied.parent != Path("/tmp") or not re.fullmatch(r"rxi\.[a-z0-9_]{8}", supplied.name):
        raise SystemExit("Dossier d’essai attendu sous /tmp/rxi.*.")
    OUT = supplied
    target = OUT / "target.qcow2"
    credentials = OUT / "credentials"
    for path in (target, credentials):
        props = path.lstat()
        if not stat.S_ISREG(props.st_mode) or props.st_uid != os.getuid():
            raise SystemExit("Fichier virtuel ordinaire appartenant à l’utilisateur requis.")
    password = credentials.read_text().strip()
    if not re.fullmatch(r"[bcdefghijklnoprstuvxy]+", password) or len(password) != password_length:
        raise SystemExit("Identifiant de test absent.")
    info = json.loads(sp.check_output(["qemu-img", "info", "--output=json", str(target)]))
    if info.get("format") != "qcow2" or info.get("virtual-size") != GEOMETRY_BYTES or "backing-filename" in info:
        raise SystemExit("Image QCOW2 de destination non conforme.")
else:
    OUT = Path(tempfile.mkdtemp(prefix="rxi.", dir="/tmp"))
    if not stat.S_ISREG(LIVE.lstat().st_mode):
        raise SystemExit("Image live non régulière : refus.")
    live_copy = OUT / "live.img"
    target = OUT / "target.qcow2"
    sp.run(["cp", "-c", str(LIVE), str(live_copy)], check=True)
    sp.run(["qemu-img", "create", "-f", "qcow2", str(target), str(GEOMETRY_BYTES)], check=True)
    grub = OUT / "grub.cfg"
    esp = f"{live_copy}@@1048576"
    sp.run(["mcopy", "-i", esp, "::/boot/grub/grub.cfg", str(grub)], check=True)
    cfg, changes = re.subn(r"(?m)^(\s*linux /Image [^\n]*ruxen\.live=1)\s*$",
                           lambda match: match.group(1) + " ruxen.autoinstall=1"
                           + (" ruxen.test-short-password=1" if args.short_test_password else ""),
                           grub.read_text())
    if changes != 1:
        raise SystemExit("Entrée live ambiguë.")
    grub.write_text(re.sub(r"(?m)^set timeout=\d+$", "set timeout=0", cfg))
    sp.run(["mcopy", "-o", "-i", esp, str(grub), "::/boot/grub/grub.cfg"], check=True)
    credentials = OUT / "credentials"
    # Characters with the same physical key on QWERTY and AZERTY.
    password = "".join(secrets.choice("bcdefghijklnoprstuvxy") for _ in range(password_length))
    credentials.write_text(password + "\n")
    share = OUT / "share"
    share.mkdir()
    answers = share / "answers"
    answers.write_text("disk=sdb\nuser=ruxen\nhost=ruxen-hp\nlocale=0\nkeyboard=0\n"
                       f"password={password}\nconfirmed=yes\n")
print(f"Journaux et disque SATA virtuel : {OUT}", flush=True)

def disk(path, kind, port, boot, extra=""):
    return ["-drive", f"if=none,id=d{port},format={kind},file={path}{extra}",
            "-device", f"ide-hd,drive=d{port},bus=ide.{port},bootindex={boot}"]

def boot(phase, install=False):
    vars_file = OUT / (phase + ".fd")
    shutil.copyfile(FW / "edk2-i386-vars.fd", vars_file)
    args = ["qemu-system-x86_64", "-machine", "q35,accel=tcg", "-cpu", "max",
            "-smp", "2", "-m", "3072", "-display", "none", "-vga", "std",
            "-device", "qemu-xhci,id=xhci", "-device", "usb-kbd,bus=xhci.0",
            "-device", "usb-tablet,bus=xhci.0",
            "-monitor", "none", "-qmp", f"unix:{OUT / (phase + '.sock')},server=on,wait=off",
            "-serial", "stdio", "-nic", "none",
            "-drive", f"if=pflash,format=raw,readonly=on,file={FW / 'edk2-x86_64-code.fd'}",
            "-drive", f"if=pflash,format=raw,file={vars_file}"]
    if install:
        args += disk(live_copy, "raw", 0, 1, ",snapshot=on")
        args += ["-virtfs", f"local,path={share},security_model=none,mount_tag=ruxen-test,readonly=on"]
    args += disk(target, "qcow2", 1 if install else 0, 2 if install else 1)
    log = (OUT / (phase + ".log")).open("wb", buffering=0)
    return sp.Popen(args, stdin=sp.PIPE, stdout=sp.PIPE, stderr=log), log

def send(proc, line):
    proc.stdin.write(line.encode() + b"\n")
    proc.stdin.flush()

def see(proc, log, condition, timeout):
    transcript = b""
    until = time.monotonic() + timeout
    with selectors.DefaultSelector() as selector:
        selector.register(proc.stdout, selectors.EVENT_READ)
        while time.monotonic() < until:
            if not selector.select(max(0, min(3, until - time.monotonic()))):
                if proc.poll() is not None:
                    break
                continue
            data = os.read(proc.stdout.fileno(), 8192)
            if not data:
                break
            log.write(data)
            transcript = (transcript + data)[-262144:]
            if re.search(rb"(?m)^ERROR ", transcript):
                raise RuntimeError("L'installateur a signalé un échec.")
            if re.search(condition, transcript):
                return
    raise TimeoutError(f"Marqueur absent, voir {log.name}: {condition!r}")

def graphical_login(phase):
    with socket.socket(socket.AF_UNIX) as sock:
        sock.settimeout(20)
        sock.connect(str(OUT / (phase + ".sock")))
        with sock.makefile("rwb") as stream:
            def read_reply():
                while True:
                    line = stream.readline()
                    if not line:
                        raise RuntimeError("Le moniteur QEMU a été fermé.")
                    msg = json.loads(line)
                    if "event" not in msg:
                        if "error" in msg:
                            raise RuntimeError("Erreur du moniteur QEMU")
                        return msg

            def request(name, **args):
                stream.write(json.dumps({"execute": name, "arguments": args}).encode() + b"\n")
                stream.flush()
                return read_reply().get("return")

            read_reply()
            request("qmp_capabilities")
            request("screendump", filename=str(OUT / (phase + "-login.ppm")))
            for key in (*password, "ret"):
                request("human-monitor-command", **{"command-line": "sendkey " + key + " 70"})
                time.sleep(0.13)

def screenshot(phase):
    with socket.socket(socket.AF_UNIX) as sock:
        sock.settimeout(20)
        sock.connect(str(OUT / (phase + ".sock")))
        sock.sendall(b'{"execute":"qmp_capabilities"}\n')
        with sock.makefile("rb") as stream:
            for _ in range(8):
                if "return" in json.loads(stream.readline()):
                    break
            command = {"execute": "screendump", "arguments": {"filename": str(OUT / (phase + "-desktop.ppm"))}}
            sock.sendall(json.dumps(command).encode() + b"\n")
            for _ in range(8):
                reply = json.loads(stream.readline())
                if "return" in reply:
                    return
                if "error" in reply:
                    break
    raise RuntimeError("Capture du bureau indisponible.")

def close(proc, log):
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=15)
        except sp.TimeoutExpired:
            proc.kill()
            proc.wait()
    log.close()

if not args.reuse:
    proc, log = boot("install", install=True)
    try:
        see(proc, log, rb"STEP 7 Installation termin", 1800)
    finally:
        close(proc, log)
        answers.unlink()
    print("Installation et contrôle des copies A/B terminés.", flush=True)

token = secrets.token_hex(8)
for phase in ("first-boot", "second-boot"):
    proc, log = boot(phase)
    try:
        see(proc, log, rb"login: ", 600)
        send(proc, "ruxen")
        see(proc, log, rb"Password: ?", 60)
        send(proc, password)
        see(proc, log, rb"[$] ", 90)
        if phase == "first-boot":
            send(proc, "printf %s " + token + " > \"$HOME/.ruxen-qualification\"; sync")
        send(proc, "[ \"$(id -u)\" = 1000 ] && grep -q '^/dev/sda4 /data ext4 rw' /proc/mounts && "
             "test \"$(cat \"$HOME/.ruxen-qualification\")\" = " + token +
             " && test -c /dev/fb0 && ruxen-perf --samples 1 --interval 1 >/dev/null"
             " && for i in $(seq 1 60); do if grep -qx ready /run/ruxen-login-ready 2>/dev/null; then printf '\\n%s\\n' RUXEN_QA_PASSED; break; fi; sleep 2; done")
        see(proc, log, rb"(?:^|[\r\n])RUXEN_QA_PASSED(?=[\r\n]|$)", 240)
        time.sleep(3)
        graphical_login(phase)
        send(proc, "for i in $(seq 1 90); do if pgrep -u 1000 -f '[r]uxen-desktop --panel' >/dev/null"
             " && pgrep -u 1000 -f '[r]uxen-desktop --status' >/dev/null; then echo RUXEN_GUI_PASSED; break; fi; sleep 2; done")
        see(proc, log, rb"(?:^|[\r\n])RUXEN_GUI_PASSED(?=[\r\n]|$)", 240)
        time.sleep(4)
        screenshot(phase)
        if phase == "second-boot":
            send(proc, 'rm -f "$HOME/.ruxen-qualification"; sync; printf "\\n%s\\n" RUXEN_QA_SYNCED')
            see(proc, log, rb"(?:^|[\r\n])RUXEN_QA_SYNCED(?=[\r\n]|$)", 90)
    finally:
        close(proc, log)
sp.run(["qemu-img", "check", str(target)], check=True)
print("OK : démarrage UEFI autonome deux fois, session, données persistantes, X11 et mesure.", flush=True)
