#!/usr/bin/env python3
"""Real VM: install signed RPKs, reboot with the live disk still present, log in."""
import json, os, re, secrets, signal, socket, string, subprocess, tempfile, time, sys, shutil
from pathlib import Path
ROOT=Path(__file__).resolve().parent.parent
OUT=Path(os.environ.get('RUXEN_TEST_OUTPUT',str(ROOT/'build/desktop-test')));OUT.mkdir(parents=True,exist_ok=True)
password=''.join(secrets.choice(string.ascii_lowercase) for _ in range(16))
env=dict(os.environ,RUXEN_TEST_PASSWORD=password)
if len(sys.argv)==3 and sys.argv[1]=='--reuse':
    testdir=Path(sys.argv[2]).resolve()
    if not testdir.name.startswith('ruxen-install.') or not (testdir/'target.img').is_file():raise SystemExit('Cible temporaire de test requise')
    with tempfile.TemporaryDirectory(prefix='ruxen-repair-') as patch:
        patch=Path(patch)
        shutil.copy(ROOT/'initramfs/etc/ruxen-console-login',patch/'ruxen-console-login')
        shutil.copy(ROOT/'initramfs/console-login.svc',patch/'20-console.svc')
        shutil.copy(ROOT/'initramfs/etc/start-desktop',patch/'start-desktop')
        shutil.copy(ROOT/'initramfs/etc/nsswitch.conf',patch/'nsswitch.conf')
        shutil.copy(ROOT/'initramfs/etc/ruxen-storage',patch/'ruxen-storage')
        shutil.copy(ROOT/'initramfs/etc/ruxen-network',patch/'ruxen-network')
        shutil.copy(ROOT/'initramfs/etc/start-network',patch/'start-network')
        shutil.copy(ROOT/'initramfs/etc/udhcpc.script',patch/'udhcpc.script')
        shutil.copy(ROOT/'build/desktop/ruxen-login',patch/'ruxen-login')
        shutil.copy(ROOT/'build/desktop/packages/ruxen-desktop.rpk',patch/'desktop.rpk')
        shutil.copy(ROOT/'userland/desktop/config/etc/xdg/openbox/login.xml',patch/'login.xml')
        startup=(patch/'start-desktop').read_text().replace('/usr/bin/ruxen-login >>','RUXEN_LOGIN_DEBUG=1 /usr/bin/ruxen-login >>')
        (patch/'start-desktop').write_text(startup)
        shutil.copy(ROOT/'userland/desktop/config/etc/X11/xorg-ruxen-drm.conf',patch/'xorg-ruxen-drm.conf')
        hashed=subprocess.check_output(['/opt/homebrew/bin/openssl','passwd','-6','-stdin'],input=(password+'\n').encode()).decode().strip()
        repair_script = """#!/bin/sh
set -e
tar -xpzf /run/repair/desktop.rpk --strip-components=1 -C / root
cp /run/repair/ruxen-console-login /etc/ruxen-console-login
chmod 755 /etc/ruxen-console-login
cp /run/repair/20-console.svc /etc/services.d/20-console.svc
cp /run/repair/start-desktop /etc/start-desktop
cp /run/repair/nsswitch.conf /etc/nsswitch.conf
cp /run/repair/ruxen-storage /etc/ruxen-storage
cp /run/repair/ruxen-network /etc/ruxen-network
chmod 755 /etc/ruxen-network
cp /run/repair/start-network /etc/start-network
cp /run/repair/udhcpc.script /etc/udhcpc.script
chmod 755 /etc/udhcpc.script
chmod 755 /etc/start-network
chmod 755 /etc/ruxen-storage
cp /run/repair/login.xml /etc/xdg/openbox/login.xml
cp /run/repair/ruxen-login /usr/bin/ruxen-login
chmod 755 /usr/bin/ruxen-login
cp /run/repair/xorg-ruxen-drm.conf /etc/X11/xorg-ruxen-drm.conf
chmod 755 /etc/start-desktop
cat > /etc/shadow <<'SHADOW'
root:!:DAYS:0:99999:7:::
testuser:HASH:DAYS:0:99999:7:::
SHADOW
chmod 600 /etc/shadow
echo 'Ruxen OS' > /etc/issue
mkdir -p /etc/default
echo 'XKBLAYOUT=us' > /etc/default/keyboard
chmod 755 /etc/default /etc/ruxen
chmod 644 /etc/default/keyboard /etc/ruxen/keyboard /etc/ruxen/locale /etc/ruxen/desktop-user /etc/hosts /etc/hostname /etc/passwd /etc/group
chmod 644 /etc/resolv.conf
mount /dev/vda3 /data
rm -f /data/system/etc/upper/shadow
/usr/bin/fc-cache -f
mkdir -p /data/system/fontconfig
cp -a /var/cache/fontconfig/. /data/system/fontconfig/
sync
echo RUXEN_REPAIR_DONE
/bin/busybox poweroff -f
"""
        (patch/'apply').write_text(repair_script.replace('HASH',hashed).replace('DAYS',str(int(time.time()//86400))))
        with (OUT/'repair.log').open('w') as log:
            repair=subprocess.Popen(['qemu-system-aarch64','-machine','virt,accel=hvf','-cpu','host','-m','1G','-nographic','-monitor','none','-kernel',str(ROOT/'images/Image'),'-append','root=/dev/vda2 rw console=ttyAMA0 init=/bin/sh loglevel=3','-drive',f'if=none,id=target,format=raw,file={testdir}/target.img','-device','virtio-blk-pci,drive=target','-virtfs',f'local,path={patch},security_model=none,mount_tag=ruxen-repair,readonly=on'],stdin=subprocess.PIPE,stdout=log,stderr=log)
            try:
                end=time.monotonic()+20
                while '# ' not in (OUT/'repair.log').read_text(errors='replace'):
                    if repair.poll() is not None or time.monotonic()>end:raise RuntimeError('Console de réparation absente')
                    time.sleep(.1)
                repair.stdin.write(b'mount -t proc proc /proc; mkdir -p /run/repair; mount -t 9p -o trans=virtio,version=9p2000.L,ro ruxen-repair /run/repair; /bin/sh /run/repair/apply\n');repair.stdin.flush();repair.wait(timeout=30)
            finally:
                if repair.poll() is None:repair.terminate();repair.wait()
        assert 'RUXEN_REPAIR_DONE' in (OUT/'repair.log').read_text()
else:
    result=subprocess.run([str(ROOT/'scripts/test-install.sh')],env=env,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    (OUT/'installation-result.log').write_text(result.stdout)
    print(result.stdout,flush=True)
    if result.returncode: raise SystemExit(result.returncode)
    match=re.search(r'Journaux de test : (.+)',result.stdout)
    testdir=Path(match[1].strip())
with tempfile.TemporaryDirectory(prefix='ruxen-desktop-test-') as tmp:
    tmp=Path(tmp);varsfile=tmp/'vars.fd'
    with varsfile.open('wb') as f:f.truncate(64*1024*1024)
    args=['qemu-system-aarch64','-machine','virt,accel=hvf','-cpu','host','-smp','2','-m','3G','-display','none',
          '-device','virtio-gpu-pci,xres=1280,yres=800','-device','qemu-xhci,id=xhci','-device','virtio-keyboard-pci','-device','usb-tablet,bus=xhci.0',
          '-qmp',f'unix:{tmp}/qmp.sock,server=on,wait=off','-monitor',f'unix:{tmp}/mon.sock,server=on,wait=off',
          '-serial','stdio','-drive',f'if=pflash,format=raw,readonly=on,file={os.environ.get("RUXEN_FIRMWARE","/opt/homebrew/share/qemu/edk2-aarch64-code.fd")}',
          '-drive',f'if=pflash,format=raw,file={varsfile}',
          '-drive',f'if=none,id=live,format=raw,snapshot=on,file={testdir}/live.img','-device','virtio-blk-pci,drive=live',
          '-drive',f'if=none,id=target,format=raw,file={testdir}/target.img','-device','virtio-blk-pci,drive=target',
          '-netdev','user,id=net0','-device','virtio-net-pci,netdev=net0']
    # Enable only the non-secret input-length diagnostics in this temporary fixture.
    subprocess.run(['mcopy','-o','-i',str(testdir/'target.img')+'@@1048576','::/boot/grub/grub.cfg',str(tmp/'target.cfg')],check=True)
    cfg=re.sub(r'(\s+ruxen.debug-input=1)+','',(tmp/'target.cfg').read_text()).replace('quiet loglevel=3','quiet loglevel=3 ruxen.debug-input=1').replace('mac80211_hwsim.radios=0','mac80211_hwsim.radios=2')
    (tmp/'target.cfg').write_text(cfg)
    for destination in ('::/boot/grub/grub.cfg','::/ruxen-installed.cfg'):
        subprocess.run(['mcopy','-o','-i',str(testdir/'target.img')+'@@1048576',str(tmp/'target.cfg'),destination],check=True)
    # Restore the original live GRUB config (the installation test overrides it).
    subprocess.run(['mcopy','-o','-i',str(ROOT/'images/os.img')+'@@1048576','::/boot/grub/grub.cfg',str(tmp/'grub.cfg')],check=True)
    subprocess.run(['mcopy','-o','-i',str(testdir/'live.img')+'@@1048576',str(tmp/'grub.cfg'),'::/boot/grub/grub.cfg'],check=True)
    with (OUT/'serial.log').open('w') as log:
        proc=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=log,stderr=log,start_new_session=True)
        def serial():return (OUT/'serial.log').read_text(errors='replace')
        def wait(predicate,seconds=90):
            end=time.monotonic()+seconds
            while time.monotonic()<end:
                if predicate():return
                if proc.poll() is not None:raise RuntimeError('QEMU a quitté')
                time.sleep(.2)
            raise RuntimeError('Délai dépassé : '+str(OUT/'serial.log'))
        try:
            wait(lambda:(tmp/'qmp.sock').exists())
            q=socket.socket(socket.AF_UNIX);q.settimeout(5);q.connect(str(tmp/'qmp.sock'));stream=q.makefile('rwb',buffering=0);json.loads(stream.readline())
            def request(name,arguments=None):
                stream.write((json.dumps({'execute':name,'arguments':arguments or {}})+'\n').encode())
                while True:
                    response=json.loads(stream.readline())
                    if 'error' in response:raise RuntimeError(str(response['error']))
                    if 'return' in response:return response['return']
            request('qmp_capabilities')
            wait(lambda:'login:' in serial())
            proc.stdin.write(b'testuser\n');proc.stdin.flush();wait(lambda:'Password:' in serial())
            proc.stdin.write((password+'\n').encode());proc.stdin.flush();wait(lambda:'ruxen$' in serial())
            proc.stdin.write(b'stty -echo; echo RUXEN_ECHO_DISABLED\n');proc.stdin.flush()
            wait(lambda:serial().count('RUXEN_ECHO_DISABLED')>=2,20)
            replies=[0]
            def guest(command):
                replies[0]+=1;marker='RUXEN_REPLY_%d'%replies[0];offset=len(serial())
                proc.stdin.write((command+'; echo '+marker+'\n').encode());proc.stdin.flush()
                wait(lambda:marker in serial()[offset:],25)
                return '\n'+serial()[offset:]
            boot=guest('cat /proc/cmdline; cat /proc/mounts | grep " /data "')
            assert 'ruxen.live=1' not in boot, 'Le support live a été redémarré'
            def ready():
                output=guest('test -S /tmp/.X11-unix/X0 && echo GRAPHICS_READY')
                return '\nGRAPHICS_READY\n' in output
            wait(ready,90)
            # Wait for the USB keyboard to be registered before typing a secret.
            wait(lambda: '\nINPUT_READY\n' in guest('grep -qi "Adding extended input device.*keyboard" /var/log/Xorg.0.log && echo INPUT_READY'),30)
            wait(lambda: '\nLOGIN_READY\n' in guest('test -f /run/ruxen-login-ready && echo LOGIN_READY'),90)
            time.sleep(2)
            request('human-monitor-command',{'command-line':'screendump '+str(OUT/'login.ppm')})
            def key(code):
                parts=code.split('-')
                # Touches une à une (modificateurs d'abord), comme un humain.
                for part in parts:
                    request('input-send-event',{'events':[{'type':'key','data':{'down':True,'key':{'type':'qcode','data':part}}}]});time.sleep(.03)
                time.sleep(.06)
                for part in reversed(parts):
                    request('input-send-event',{'events':[{'type':'key','data':{'down':False,'key':{'type':'qcode','data':part}}}]});time.sleep(.03)
                time.sleep(.06)
            print(guest('cat /etc/default/keyboard; cat /run/ruxen-display-state'),flush=True)
            def click(x,y):
                request('input-send-event',{'events':[
                    {'type':'abs','data':{'axis':'x','value':round(x*32767/1279)}},
                    {'type':'abs','data':{'axis':'y','value':round(y*32767/799)}}]})
                time.sleep(.1)
                for down in (True,False):
                    request('input-send-event',{'events':[{'type':'btn','data':{'down':down,'button':'left'}}]})
                    time.sleep(.1)
            click(640,384)
            for index,char in enumerate(password):
                expected=index+1
                for attempt in range(3):
                    key(char)
                    end=time.monotonic()+2
                    while time.monotonic()<end:
                        output=guest('cat /run/ruxen-login-input-length')
                        values=re.findall(r'\n(\d+)\n',output)
                        length=int(values[-1]) if values else 0
                        if length==expected:break
                        if length>expected:raise RuntimeError('Touche répétée par le clavier virtuel')
                        time.sleep(.1)
                    if length==expected:break
                else:raise RuntimeError('Touche non reçue par la fenêtre de connexion')
            key('ret')
            def session_ready():
                output=guest('ps -eo uid,args | grep "[r]uxen-desktop --panel"')
                return 'ruxen-desktop --panel' in output.split('\n',1)[-1]
            try:wait(session_ready,30)
            except Exception:
                print(guest('cat /run/ruxen-desktop-errors; tail -n 25 /var/log/Xorg.0.log; ps -eo uid,args'),flush=True)
                request('human-monitor-command',{'command-line':'screendump '+str(OUT/'failed.ppm')})
                raise
            time.sleep(3)
            request('human-monitor-command',{'command-line':'screendump '+str(OUT/'desktop.ppm')})
            guest('export DISPLAY=:0 XAUTHORITY=/run/ruxen/Xauthority LANG=C.UTF-8 LC_ALL=C.UTF-8; rm -f "$HOME/terminal-proof"; rmdir "$HOME/Documents/essai-ruxen" 2>/dev/null || true')
            # La proposition de migration du premier démarrage est capturée plus loin, à la demande.
            guest('mkdir -p "$HOME/.config/ruxen" && : > "$HOME/.config/ruxen/migration-proposee"')
            guest("panel_pid=$(pgrep -f '(^|/)ruxen-desktop --panel$' | head -n 1); export DBUS_SESSION_BUS_ADDRESS=$(tr '\\000' '\\n' < /proc/$panel_pid/environ | sed -n 's/^DBUS_SESSION_BUS_ADDRESS=//p')")
            guest('export XDG_DATA_DIRS="/usr/local/share:/usr/share:$HOME/.local/share/flatpak/exports/share:/var/lib/flatpak/exports/share"')
            bus=guest('dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.ListNames')
            assert 'org.ruxen.Desktop.Panel' in bus, 'Le test doit utiliser le bus du bureau utilisateur'
            def snap(name):
                request('human-monitor-command',{'command-line':'screendump '+str(OUT/(name+'.ppm'))})
            def start(command):
                guest('( '+command+' > /tmp/ruxen-app-test.log 2>&1 & )')
                time.sleep(3)
            def geometry(title):
                tree=guest('xwininfo -root -tree')
                for line in tree.splitlines():
                    if '"'+title+'"' not in line and '— '+title+'"' not in line:continue
                    matches=list(re.finditer(r'(\d+)x(\d+)\+(-?\d+)\+(-?\d+)\s+\+(-?\d+)\+(-?\d+)',line))
                    if matches:
                        m=matches[-1];return int(m[5]),int(m[6]),int(m[1]),int(m[2])
                raise RuntimeError('Fenêtre absente : '+title+'\n'+tree+'\n'+guest('cat /tmp/ruxen-app-test.log'))
            def type_text(text):
                mapping={' ':'spc','-':'minus','>':'shift-dot','.':'dot','/':'slash','_':'shift-minus',':':'shift-semicolon'}
                for char in text:
                    key(mapping.get(char,'shift-'+char.lower() if char.isupper() else char))
            def settle_welcome():
                # L'animation d'accueil couvre l'écran ~2 s : attendre sa fin avant de cliquer.
                guest('for i in $(seq 1 60); do pidof ruxen-welcome >/dev/null || break; sleep .1; done')
            settle_welcome()
            # A command entered through the actual VTE GUI must execute in its PTY.
            start('/usr/bin/ruxen-desktop --terminal')
            x,y,w,h=geometry('Terminal');click(x+w//2,y+h//2)
            type_text('echo terminal-ok > terminal-proof');key('ret')
            type_text('declare -p PROMPT_COMMAND PS1 > prompt-proof');key('ret');time.sleep(1)
            print('Invite du terminal :',guest('cat "$HOME/prompt-proof"'),flush=True)
            wait(lambda:'\nterminal-ok\n' in guest('cat "$HOME/terminal-proof"'),15)
            snap('terminal')
            network=guest('/usr/bin/curl --connect-timeout 8 --max-time 15 -fsI https://www.kernel.org/; stat -c %a /etc/resolv.conf; /usr/bin/ruxen-admin network status')
            (OUT/'network.log').write_text(network)
            assert '200' in network and 'internet=1' in network
            start('/usr/bin/ruxen-desktop --files')
            x,y,w,h=geometry('Fichiers')
            snap('files');print(guest("sed -n '/GtkWindow\\[statusbar\\]/,+30p' /run/ruxen-desktop-errors"),flush=True)
            # L'accueil affiche « Actions rapides » : ouvrir Documents (colonne latérale) avant le menu contextuel.
            click(x+60,y+340);time.sleep(1.5);snap('files-documents')
            # Context menu on blank space -> create a directory with the real dialog.
            request('input-send-event',{'events':[{'type':'abs','data':{'axis':'x','value':round((x+w-70)*32767/1279)}},{'type':'abs','data':{'axis':'y','value':round((y+h-180)*32767/799)}}]})
            for down in (True,False):request('input-send-event',{'events':[{'type':'btn','data':{'down':down,'button':'right'}}]})
            time.sleep(.5);snap('files-context')
            tree=guest('xwininfo -root -tree')
            menus=[]
            for line in tree.splitlines():
                matches=list(re.finditer(r'(\d+)x(\d+)\+(-?\d+)\+(-?\d+)\s+\+(-?\d+)\+(-?\d+)',line))
                if matches:
                    m=matches[-1]
                    if 150<=int(m[1])<=320 and 70<=int(m[2])<=200:menus.append((int(m[5]),int(m[6])))
            assert menus, 'Menu contextuel absent'
            mx,my=menus[0];click(mx+50,my+16);time.sleep(1)
            snap('files-create-dialog')
            geometry('Nouveau dossier');key('ctrl-a');type_text('essai-ruxen');snap('files-name-entered');key('ret');time.sleep(1);snap('files-created');print(guest('ls -lab "$HOME/Documents"'),flush=True)
            assert '\nDIRECTORY_OK\n' in guest('test -d "$HOME/Documents/essai-ruxen" && echo DIRECTORY_OK')
            key('ctrl-l');snap('files-path');key('esc')
            start('/usr/bin/ruxen-desktop --launcher')
            snap('launcher')
            # Le bouton du dock (même commande) referme le lanceur.
            guest('/usr/bin/ruxen-desktop --launcher; sleep 1')
            assert 'Recherche' not in guest('xwininfo -root -tree | grep "Ruxen — Recherche" || true').split('\n',2)[-1], 'Le lanceur ne se referme pas'
            if os.environ.get('RUXEN_TEST_CHANTIER','1')=='1':
                def move(x,y):
                    request('input-send-event',{'events':[{'type':'abs','data':{'axis':'x','value':round(x*32767/1279)}},{'type':'abs','data':{'axis':'y','value':round(y*32767/799)}}]})
                def drag(x0,y0,x1,y1,steps=24):
                    move(x0,y0);time.sleep(.15)
                    request('input-send-event',{'events':[{'type':'btn','data':{'down':True,'button':'left'}}]});time.sleep(.15)
                    for i in range(1,steps+1):
                        move(x0+(x1-x0)*i/steps,y0+(y1-y0)*i/steps);time.sleep(.04)
                    time.sleep(.5);snap('snap-preview')
                    request('input-send-event',{'events':[{'type':'btn','data':{'down':False,'button':'left'}}]});time.sleep(1.2)
                # Ancrage : la barre de titre du Terminal glissée contre le bord gauche.
                print(guest('ls -la ~/.bashrc ~/.profile ~/.bash_profile 2>&1; readlink -f /bin/bash /bin/sh; TERM=xterm-256color bash -i -c "declare -p PROMPT_COMMAND PS1; type __ruxen_ps1 | head -2" 2>&1 | tail -6'),flush=True)
                print(guest('grep -c __ruxen_ps1 /etc/bash.bashrc; for p in $(pgrep -x bash); do tr "\\0" "\\n" </proc/$p/environ | grep -E "^TERM=" ; done'),flush=True)
                start('/usr/bin/ruxen-desktop --terminal')  # ramène le Terminal devant (Fichiers reste derrière pour l'assistant)
                tx,ty,tw,th=geometry('Terminal')
                drag(tx+tw//2,ty+18,0,400)
                tx,ty,tw,th=geometry('Terminal');print('Terminal ancré :',tx,ty,tw,th,flush=True)
                snap('snap-assist')
                assert tx<=4 and 600<=tw<=660, 'Ancrage à gauche raté : %r'%((tx,ty,tw,th),)
                # L'assistant propose Fichiers : un clic le met dans l'autre moitié.
                assist=guest('xwininfo -root -tree | grep "partage d" || true')
                if 'partage' in assist:
                    click(810,190);time.sleep(1.5);snap('snap-split')
                    fx,fy,fw,fh=geometry('Fichiers');print('Fichiers :',fx,fy,fw,fh,flush=True)
                    assert fx>=630 and 600<=fw<=660, 'Partage d’écran raté'
                else:key('esc')
                # Super+→ envoie la fenêtre active à droite.
                click(tx+tw//2,ty+th//2);key('meta_l-right');time.sleep(1.2)
                rx,ry,rw,rh=geometry('Terminal');print('Super+→ :',rx,ry,rw,rh,flush=True)
                assert rx>=630, 'Super+→ inopérant'
                # Gestionnaire des tâches (Ctrl+Maj+Échap).
                key('ctrl-shift-esc')
                shown=guest('for i in $(seq 1 40); do xwininfo -root -tree | grep -q "Gestionnaire des t" && { echo TASKS_SHOWN_AFTER_$i; break; }; sleep .25; done; pgrep -l ruxen-tasks')
                print('Ctrl+Maj+Échap :',shown.strip().splitlines()[-3:],flush=True)
                if 'TASKS_SHOWN_AFTER' not in shown:
                    print('Ctrl+Maj+Échap sans effet ; lancement direct :',flush=True)
                    start('/usr/bin/ruxen-tasks');print(guest('cat /tmp/ruxen-app-test.log; pgrep -a ruxen-tasks'),flush=True)
                geometry('Gestionnaire des tâches');snap('tasks')
                key('alt-f4');time.sleep(.5)
                # Paramètres : nouvelles pages, puis mode sombre et accent bleu.
                for page in ('Apparence','Polices','Clavier','Multitâche','Stockage','Applications par défaut'):
                    guest('( /usr/bin/ruxen-desktop --settings "%s" >/tmp/ruxen-app-test.log 2>&1 & ); sleep 2'%page)
                    if page=='Apparence':geometry('Paramètres')
                    snap('settings-'+page.lower().replace(' ','-'))
                # Nouvelles pages et applications (captures, sans bloquer le test).
                for page in ('Confidentialité','Mise à jour','Disques','Concentration','Mode léger','Intelligence artificielle','Sauvegarde','Réparer','Tableau de confiance'):
                    guest('( /usr/bin/ruxen-desktop --settings "%s" >/tmp/ruxen-app-test.log 2>&1 & ); sleep 3'%page)
                    snap('settings-'+page.lower().replace(' ','-'))
                guest('pkill -f "ruxen-desktop --settings"')
                print(guest('cp /usr/share/ruxen/wallpaper.png ~/Images/horizon.png; xdg-mime query default image/png; xdg-mime query default application/pdf; xdg-mime query default video/mp4'),flush=True)
                for name,command,title in (('photos','xdg-open ~/Images/horizon.png','Photos'),('documents','/usr/bin/ruxen-documents','Documents'),
                                           ('video-editor','/usr/bin/ruxen-video-editor','Montage'),('camera','/usr/bin/ruxen-camera','Caméra'),
                                           ('disks','/usr/bin/ruxen-disks','Disques'),('backup','/usr/bin/ruxen-backup','Temps'),
                                           ('migrate','/usr/bin/ruxen-migrate','cup'),('maps','/usr/lib/ruxen/apps/Cartes.rxapp/bin/ruxen-maps geo:48.8584,2.2945','Cartes'),
                                           ('assistant','/usr/bin/ruxen-assistant','Assistant'),('vms','/usr/bin/ruxen-vms','Machines')):
                    start(command);time.sleep(3);snap('app-'+name)
                    print(name,'→',guest('xwininfo -root -tree | grep -c "%s" ; tail -3 /tmp/ruxen-app-test.log'%title).strip().replace('\n',' | '),flush=True)
                    key('alt-f4');time.sleep(.8)
                guest('pkill -f "ruxen-desktop --settings"; mkdir -p ~/.config/ruxen; printf "[Desktop]\\ntheme-mode=sombre\\naccent=bleu\\n" >> ~/.config/ruxen/desktop.ini; ruxen-desktop --apply-theme')
                start('/usr/bin/ruxen-desktop --settings Apparence');time.sleep(1);snap('settings-sombre')
                guest('pkill -f "ruxen-desktop --settings"; sed -i "/^theme-mode=/d;/^accent=/d" ~/.config/ruxen/desktop.ini; ruxen-desktop --apply-theme')
                # Wi-Fi de bout en bout : 2 radios mac80211_hwsim ; wlan1 = point d'accès
                # (hostapd + DHCP BusyBox), wlan0 = station pilotée comme par l'interface.
                radios=guest('ls /sys/class/net')
                if 'wlan1' in radios:
                    wifi_pass=''.join(secrets.choice(string.ascii_lowercase) for _ in range(14))
                    ap=('set -e\n'
                        'printf "interface=wlan1\\ndriver=nl80211\\nssid=RuxenTest\\nchannel=6\\nhw_mode=g\\nwpa=2\\nwpa_passphrase=%s\\nwpa_key_mgmt=WPA-PSK\\nrsn_pairwise=CCMP\\n" > /run/ap.conf\n'
                        'ip link set wlan1 up\nip addr add 10.42.0.1/24 dev wlan1\nhostapd -B /run/ap.conf >/run/ap.log 2>&1\n'
                        'printf "start 10.42.0.10\\nend 10.42.0.50\\ninterface wlan1\\nopt subnet 255.255.255.0\\n" > /run/udhcpd.conf\n'
                        'touch /run/udhcpd.leases\nbusybox udhcpd /run/udhcpd.conf\necho AP_READY\n')%wifi_pass
                    import base64
                    guest('echo %s | base64 -d > /tmp/ap.sh'%base64.b64encode(ap.encode()).decode())
                    out=guest('printf "%%s\\n" "%s" | sudo -S -p "" sh /tmp/ap.sh 2>&1 | tail -n 5; rm -f /tmp/ap.sh'%password)
                    print('Point d’accès :',out.strip().splitlines()[-3:],flush=True)
                    time.sleep(3)
                    listing=guest('/usr/bin/ruxen-admin network wifi-list')
                    (OUT/'wifi-list.log').write_text(listing)
                    assert 'RuxenTest' in listing, 'RuxenTest absent du scan Wi-Fi'
                    conn=guest('printf "%%s\\n" "%s" | /usr/bin/ruxen-admin network wifi-connect RuxenTest; echo WIFI_STATUS=$?; /usr/bin/ruxen-admin network status'%wifi_pass)
                    (OUT/'wifi-connect.log').write_text(conn.replace(wifi_pass,'***'))
                    print('Wi-Fi :',[l for l in conn.splitlines() if 'WIFI_STATUS' in l or l.startswith(('ssid=','ip=','iface='))],flush=True)
                    assert 'WIFI_STATUS=0' in conn, 'Connexion Wi-Fi échouée'
                    start('/usr/bin/ruxen-desktop --settings Wi-Fi');time.sleep(2);snap('settings-wifi')
                    guest('pkill -f "ruxen-desktop --settings"')
                    forget=guest('/usr/bin/ruxen-admin network wifi-forget RuxenTest; echo FORGET=$?; /usr/bin/ruxen-admin network status')
                    print('Oubli du réseau :',[l for l in forget.splitlines() if l.startswith(('FORGET','iface=','internet='))],flush=True)
                else:
                    print('Pas de radios hwsim : test Wi-Fi ignoré',flush=True)
                # Menu rapide réseau (icône ⇄ de la barre d'état).
                click(63,16);time.sleep(2);snap('network-popover');key('esc')
                time.sleep(.5);click(640,16);time.sleep(1.5);snap('calendar');key('esc');time.sleep(.5)
                # Tour 4 : barre « Îlot » (compacte, avec musique, puis panneau et ses onglets).
                snap('ilot-compact')
                # Aucun son livré : fabriquer 60 s de tonalité WAV dans le dossier de l'utilisateur.
                guest('''python3 -c "import wave,math,struct,os;p=os.path.expanduser('~/Essai Ruxen.wav');w=wave.open(p,'wb');w.setnchannels(1);w.setsampwidth(2);w.setframerate(22050);w.writeframes(b''.join(struct.pack('<h',int(3000*math.sin(i*0.06))) for i in range(22050*60)));w.close()"''')
                start('/usr/bin/ruxen-media "$HOME/Essai Ruxen.wav"');time.sleep(4);snap('ilot-musique')
                click(640,16);time.sleep(1.5);snap('ilot-panneau')
                for i,onglet in enumerate(('journee','etagere','actions')):
                    click((435,529,612)[i],80);time.sleep(1);snap('ilot-'+onglet)
                key('esc');time.sleep(.5)
                guest('pkill -f ruxen-media; rm -f "$HOME/Essai Ruxen.wav"')
                # Lecteur multimédia, capture d'écran, couche Debian.
                start('/usr/bin/ruxen-media');geometry('Lecteur multimédia');snap('media');key('alt-f4')
                guest('/usr/bin/ruxen-snap --capture')
                assert '\nCAPTURE_OK\n' in guest('ls "$HOME"/Images/Captures/*.png >/dev/null 2>&1 && echo CAPTURE_OK'), 'Capture absente'
                compat=guest('ruxen-compat status; ls -l /usr/share/ruxen/compat/')
                (OUT/'compat.log').write_text(compat)
                if os.environ.get('RUXEN_TEST_APT')=='1':
                    out=guest('(yes | ruxen-compat init >/tmp/compat-init.log 2>&1; apt install -y cowsay >/tmp/apt.log 2>&1; echo APT_STATUS=$?) ; tail -n 30 /tmp/compat-init.log /tmp/apt.log; ls ~/.local/bin | head')
                    (OUT/'apt.log').write_text(out)
                    assert 'APT_STATUS=0' in out, 'apt install a échoué'
                    assert 'Moo' in guest('cowsay Moo') or 'Moo' in guest('~/.local/bin/cowsay Moo')
            # Browser must actually create a rendered web process, with HTTPS.
            start('/usr/bin/ruxen-browser https://www.kernel.org/')
            time.sleep(8);geometry('Navigateur');snap('browser')
            browser=guest('cat /tmp/ruxen-app-test.log; ps -eo args | grep "[W]ebKitWebProcess"')
            (OUT/'browser.log').write_text(browser)
            assert 'WebKitWebProcess' in browser and 'Failed to create' not in browser
            start('/usr/bin/ruxen-mail');geometry('Courrier');snap('mail')
            start('/usr/bin/ruxen-desktop --store');geometry('Boutique');snap('store')
            sx,sy,sw,sh=geometry('Boutique');click(sx+90,sy+152)
            wait(lambda:'\nFLATHUB_OK\n' in guest('test -s "$HOME/.local/share/flatpak/repo/flathub.trustedkeys.gpg" && echo FLATHUB_OK'),60)
            time.sleep(2);snap('store-activated')
            print(guest('ls -l /usr/bin/gpg*; gpg --show-keys "$HOME/.local/share/flatpak/repo/flathub.trustedkeys.gpg"; cat "$HOME/.local/share/flatpak/repo/config"'),flush=True)
            print(guest('echo BUS=$DBUS_SESSION_BUS_ADDRESS; dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.ListNames; ls -ld /var/run /var/lock /run/dbus /run/user/1000'),flush=True)
            catalog=guest('flatpak remote-info --user flathub org.gnome.Calculator')
            (OUT/'flatpak-catalog.log').write_text(catalog)
            assert 'org.gnome.Calculator' in catalog and 'aarch64' in catalog
            if os.environ.get('RUXEN_TEST_FLATPAK_INSTALL')=='1':
                guest('( rm -f "$HOME/flatpak-install.status"; flatpak --verbose --ostree-verbose install --user --noninteractive flathub org.gnome.Calculator > "$HOME/flatpak-install.log" 2>&1; echo $? > "$HOME/flatpak-install.status" ) & echo FLATPAK_STARTED')
                wait(lambda:'\nFLATPAK_DONE\n' in guest('test -f "$HOME/flatpak-install.status" && echo FLATPAK_DONE'),300)
                installed=guest('cat "$HOME/flatpak-install.status"; tail -n 100 "$HOME/flatpak-install.log"; flatpak info --user org.gnome.Calculator')
                (OUT/'flatpak-install.log').write_text(installed)
                assert '\n0\n' in installed and 'org.gnome.Calculator' in installed
                sandbox=guest('flatpak run --command=sh org.gnome.Calculator -c "echo RUXEN_FLATPAK_SANDBOX_OK"')
                (OUT/'flatpak-sandbox.log').write_text(sandbox)
                print(guest('cat /run/ruxen-flatpak-init.log; ls -la /var/lib/flatpak/repo'),flush=True)
                assert 'RUXEN_FLATPAK_SANDBOX_OK' in sandbox
                start('/usr/bin/flatpak run org.gnome.Calculator');time.sleep(4);snap('flatpak-calculator')
                run=guest('cat /tmp/ruxen-app-test.log; ps -eo args | grep "[g]nome-calculator"')
                (OUT/'flatpak-run.log').write_text(run)
                geometry('Calculator')
                guest('flatpak kill org.gnome.Calculator')
                start('/usr/bin/ruxen-desktop --launcher Calculator');snap('launcher-installed')
                key('ret');time.sleep(4);geometry('Calculator');snap('launcher-installed-open')
            # A lock must remain after a wrong password, then accept the real one.
            start('/usr/bin/ruxen-lock');snap('locked');print(guest('cat /tmp/ruxen-app-test.log; ps -eo uid,args | grep "[i]3lock"; ls -l /usr/bin/i3lock /sbin/unix_chkpwd'),flush=True)
            type_text('wrong-password');key('ret');time.sleep(3)
            assert '\nLOCKED\n' in guest('pidof i3lock >/dev/null && echo LOCKED')
            type_text(password);key('ret');time.sleep(.9);snap('unlock-welcome');time.sleep(1.1)
            assert '\nUNLOCKED\n' in guest('pidof i3lock >/dev/null || echo UNLOCKED')
            settle_welcome()
            start('/usr/bin/ruxen-desktop --settings Personnalisation')
            snap('personalization')
            px,py,pw,ph=geometry('Paramètres');click(px+595,py+215);time.sleep(2)
            prefs=guest('cat "$HOME/.config/ruxen/desktop.ini"')
            (OUT/'preferences.log').write_text(prefs)
            assert 'wallpaper=/usr/share/ruxen/' in prefs
            snap('wallpaper-applied')
            start('/usr/bin/ruxen-browser --maps');time.sleep(5);geometry('Cartes');snap('maps')
            if os.environ.get('RUXEN_TEST_NAVIGATEUR', os.environ.get('RUXEN_TEST_CHROMIUM'))=='1':
                # Navigateur Ruxen (Electron) : fenêtre, clic droit, palette, DevTools, pages internes, bloqueur, Web Store.
                def rclick(x,y):
                    request('input-send-event',{'events':[{'type':'abs','data':{'axis':'x','value':round(x*32767/1279)}},{'type':'abs','data':{'axis':'y','value':round(y*32767/799)}}]})
                    time.sleep(.1)
                    for down in (True,False):request('input-send-event',{'events':[{'type':'btn','data':{'down':down,'button':'right'}}]});time.sleep(.1)
                start('/usr/bin/ruxen-navigateur https://www.kernel.org/')
                wait(lambda:'navigateur-ruxen' in guest('xwininfo -root -tree | grep -i navigateur-ruxen | head -n 3'),90)
                time.sleep(12);snap('navigateur')
                rclick(700,450);time.sleep(1.5);snap('navigateur-context');key('esc');time.sleep(.5)
                key('ctrl-k');time.sleep(1.5);type_text('kernel');time.sleep(1.5);snap('navigateur-palette');key('esc');time.sleep(.5)
                key('f12');time.sleep(8);snap('navigateur-devtools');key('f12');time.sleep(1)
                key('ctrl-t');time.sleep(3);snap('navigateur-nouvel-onglet')
                key('ctrl-l');time.sleep(.5);type_text('www.lemonde.fr');key('ret');time.sleep(15);snap('navigateur-bloqueur')
                key('ctrl-t');time.sleep(2);key('ctrl-l');time.sleep(.5);type_text('chromewebstore.google.com');key('ret');time.sleep(15);snap('navigateur-webstore')
                key('ctrl-t');time.sleep(2);key('ctrl-l');time.sleep(.5);type_text('ruxen://extensions');key('ret');time.sleep(3);snap('navigateur-extensions')
                key('ctrl-shift-s');time.sleep(3);snap('navigateur-ecran-partage');key('ctrl-shift-s');time.sleep(1)
                info=guest('xwininfo -root -tree | grep -i ruxen-navigateur | head -n 5; ps -eo args | grep "[r]uxen-navigateur" | head -n 3; cat "$HOME/.config/ruxen-navigateur/settings.json"; echo; cat "$HOME/.config/ruxen-navigateur/session.json"; echo; tail -n 40 /tmp/ruxen-app-test.log')
                (OUT/'navigateur.log').write_text(info)
                m=re.search(r'"blockedTotal":(\d+)',info)
                print('NAVIGATEUR bloqués :', m.group(1) if m else '?', flush=True)
                guest('pkill -f /usr/lib/ruxen-navigateur || :');time.sleep(2)
            checks=guest('test ! -e /usr/bin/firefox-esr && echo NO_FIREFOX; /usr/bin/libreoffice --version; /usr/bin/vlc --version | head -n 1; /usr/bin/flatpak --version; /usr/bin/openssl version; test ! -e /usr/lib/apt/methods && grep -q ruxen-compat /usr/bin/apt-get && echo NO_APT; ls /usr/share/ruxen/installed')
            (OUT/'checks.log').write_text(checks)
            assert '\nNO_APT\n' in checks and 'NO_FIREFOX' in checks and 'LibreOffice' in checks and 'NoSuchElementException' not in checks and 'Permission denied' not in checks
            guest('rm -f "$HOME/terminal-proof"; rmdir "$HOME/Documents/essai-ruxen"')
            start('/usr/bin/ruxen-desktop --files');key('f5');snap('desktop-final')
            modes=guest('xrandr --query')
            (OUT/'display-modes.log').write_text(modes)
            if '1920x1080' in modes:
                guest('output=$(xrandr --query | awk \'/ connected/ {print $1; exit}\'); xrandr --output "$output" --mode 1920x1080')
                time.sleep(2)
                start('/usr/bin/ruxen-desktop --files');key('meta_l-left');time.sleep(1)
                start('/usr/bin/ruxen-desktop --settings Système');key('meta_l-right');time.sleep(1)
                fx,fy,fw,fh=geometry('Fichiers');sx,sy,sw,sh=geometry('Paramètres')
                assert fx<80 and sx>800, 'Placement des fenêtres incorrect : %r'%((fx,fy,fw,fh,sx,sy,sw,sh),)
                status_geometry=geometry('Ruxen — état du système')
                assert status_geometry[2]==1920 and status_geometry[3]==40
                snap('desktop-wide')
            if '--reuse' not in sys.argv or os.environ.get('RUXEN_TEST_PASSWORD_PERSIST')=='1':
                # Verify a real password change survives reboot of the installed OS.
                assert 'upperdir=/data/system/etc/upper' in guest('grep " /etc " /proc/mounts')
                new_password=''.join(secrets.choice(string.ascii_lowercase) for _ in range(20))
                offset=len(serial());proc.stdin.write(b'/usr/bin/passwd\n');proc.stdin.flush()
                wait(lambda:re.search(r'(?i)current[^\n]*password[^\n]*:',serial()[offset:]) is not None,20)
                offset=len(serial());proc.stdin.write((password+'\n').encode());proc.stdin.flush()
                wait(lambda:re.search(r'(?i)new password:',serial()[offset:]) is not None,20)
                offset=len(serial());proc.stdin.write((new_password+'\n').encode());proc.stdin.flush()
                wait(lambda:re.search(r'(?i)retype[^\n]*password:',serial()[offset:]) is not None,20)
                offset=len(serial());proc.stdin.write((new_password+'\n').encode());proc.stdin.flush()
                wait(lambda:'password updated successfully' in serial()[offset:],20)
                offset=len(serial());proc.stdin.write(b'/usr/bin/ruxen-admin reboot\n');proc.stdin.flush()
                wait(lambda:'login:' in serial()[offset:],120)
                offset=len(serial());proc.stdin.write(b'testuser\n');proc.stdin.flush()
                wait(lambda:'Password:' in serial()[offset:],20)
                offset=len(serial());proc.stdin.write((new_password+'\n').encode());proc.stdin.flush()
                wait(lambda:'ruxen$' in serial()[offset:],30)
                offset=len(serial());proc.stdin.write(b'id; echo RUXEN_PASSWORD_PERSISTED\n');proc.stdin.flush()
                wait(lambda:'uid=1000' in serial()[offset:] and serial()[offset:].count('RUXEN_PASSWORD_PERSISTED')>=2,20)
                print('OK : nouveau mot de passe conservé après redémarrage.',flush=True)
            print('OK : installation, login, terminal PTY, HTTPS, explorateur et clic droit, navigateur, Courrier, boutique, verrouillage et déverrouillage.',flush=True)
            print('Captures et contrôles : '+str(OUT),flush=True)
        finally:
            if proc.poll() is None:os.killpg(proc.pid,signal.SIGTERM)
            try:proc.wait(timeout=5)
            except subprocess.TimeoutExpired:proc.kill();proc.wait()
