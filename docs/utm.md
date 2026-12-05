# Tester Ruxen OS sous UTM (macOS, Apple Silicon)

Russel a confirmé que le mode **Virtualiser** rend sa VM 2 à 3 fois plus rapide que le mode Émuler. Pour une nouvelle VM sur Apple Silicon, choisir **Virtualiser → Linux**, puis importer `images/os.img` comme disque UEFI VirtIO. Les noms des réglages varient selon la version d'UTM.

1. Construire l'image complète et les paquets : `scripts/rebuild-all.sh` (dans Docker, voir PLAN.md) → `images/os.img`.
2. Si la VM existe déjà en mode **Virtualiser**, la conserver. Pour une ancienne VM créée avec **Émuler**, l'éteindre et vérifier **QEMU → Utiliser l'hyperviseur / Use Hypervisor** ; recréer en mode Virtualiser si elle reste lente. Garder l'architecture ARM64/aarch64, le modèle CPU `default` et le disque UEFI/GRUB personnalisé. Ne pas basculer vers le backend Apple Virtualization sans vérifier séparément les périphériques VirtIO et la console série.
   - Boot Device : **Drive Image** (pas CD/DVD), choisir `images/os.img`, **Boot UEFI** coché.
   - Architecture ARM64, machine `virt`, CPU `default`, mémoire au moins 2 Go et au moins 2 CPU. Nom : Ruxen OS. Sous QEMU avec HVF, `default` doit exposer le CPU hôte ; le contrôle dans l’invité ci-dessous prime sur ce réglage.
3. Réglages de la VM → Périphériques → **Série** : mode **TCP, serveur, port 4555**, sans attendre de connexion. (L'écran reste noir : « Display output is not active », la console du noyau est sur le port série.)
4. Lancer la VM, puis ouvrir immédiatement un Terminal macOS et lancer `nc 127.0.0.1 4555`. Appuyer sur Entrée pour solliciter le prompt série. Pour capturer le démarrage, se connecter dès que le port est ouvert. Quitter `nc` avec Ctrl+C.

Notes
- L'image fait maintenant **~1 Go** (898 Mio). UTM **copie** `os.img` dans la VM : après un nouveau `rebuild-all.sh`, remplacer le disque live de la VM (ou recréer la VM). Cette opération ne met pas à jour un système déjà installé sur un autre disque.
- Réseau UTM (partagé) : adresse en 192.168.64.x, DNS 192.168.64.1, Internet OK (ping + nslookup vérifiés).
- Vérifié sous UTM : boot UEFI → GRUB → noyau → racine ext4 `ro`, `/data` rw, init à services, shell `ruxen#`.
- À faire : générer la VM par script (lire le `config.plist` d'une VM créée à la main pour reproduire le format exact).

## Vérifier que l’accélération est active

Dans la console série (`nc 127.0.0.1 4555`), après login si nécessaire :

```sh
dmesg | grep 'Booting Linux'
grep -m1 -i 'CPU implementer' /proc/cpuinfo
cat /data/log/boot.log
```

Sur le Mac Apple Silicon avec le CPU hôte exposé par HVF, `CPU implementer : 0x61` et un MIDR de démarrage commençant par `0x61` sont attendus. `0x41` correspond à un CPU ARM émulé dans cette configuration et constitue un **indice fort** de TCG. [Linux nomme les codes `0x61` Apple et `0x41` Arm](https://github.com/torvalds/linux/blob/master/arch/arm64/include/asm/cputype.h). Le MIDR seul n’est pas une preuve universelle : UTM/QEMU peut choisir un autre modèle CPU, et l’identité peut être masquée. Après la nouvelle image, `boot.log` consignera le fabricant CPU, le nombre de CPU, la mémoire et les jalons d’uptime ; une alerte graphique apparaîtra seulement si le système reconnaît QEMU et voit un fabricant différent de `0x61`. Sans DMI ni indice QEMU dans Device Tree/ACPI, le diagnostic reste indéterminé : l’absence d’alerte ne prouve pas HVF.

[UTM : option Use Hypervisor](https://docs.getutm.app/settings-qemu/qemu/), [architecture et CPU QEMU](https://docs.getutm.app/settings-qemu/system/). UTM indique qu’une architecture invitée différente de l’hôte empêche la virtualisation et qu’une option Hypervisor activée peut retomber en émulation si elle n’est pas prise en charge. Je n’ai pas accès aux réglages de la VM de Russel pour vérifier son état réel.

**Recréer via « Virtualiser → Linux »** peut aussi convenir à une image de disque UEFI/GRUB personnalisée : UTM documente le boot UEFI Linux et l’import d’une image brute. L’option **Use Apple Virtualization** change toutefois le backend et certains périphériques (notamment la console), donc elle demande une validation séparée du disque VirtIO, de `/dev/ttyAMA0` et du clavier. Pour diagnostiquer cette lenteur sans changer ces périphériques, garder la VM QEMU existante et activer son Hypervisor est préférable. [Boot UEFI Apple](https://docs.getutm.app/settings-apple/boot/), [import de disque brut](https://docs.getutm.app/settings-apple/drive/).

## Écran de démarrage graphique (depuis le 20 nov. 2026)

Le système dessine son écran de démarrage (R tracé, RUXEN, barre de chargement) directement sur l'écran de la VM, via le framebuffer UEFI (`efifb`) et le programme `userland/splash/ruxen-splash.c`.

Dans UTM :
1. Reconstruire l'image complète (`scripts/rebuild-all.sh`, dans Docker), puis **remplacer le disque live de la VM** (UTM garde sa propre copie de `os.img`). Cette commande reconstruit aussi les paquets du bureau. Elle ne met pas à jour un système déjà installé sur un autre disque.
2. Réglages de la VM → **Affichage** : choisir **virtio-ramfb** (GPU VirtIO avec framebuffer de démarrage). Avec le nouveau noyau DRM, **virtio-gpu-pci** convient également ; préférer virtio-ramfb pour conserver un affichage pendant le relais UEFI → noyau. Garder le port série TCP 4555 pour la console et les journaux.
3. Démarrer le support live : le splash est suivi de l'installateur graphique. Après installation et démarrage du système installé, le splash doit être suivi de l'écran de connexion graphique. Le port série TCP 4555 reste disponible comme console de secours (`nc 127.0.0.1 4555`).

Si l'écran reste sur le splash, connecter la console série et vérifier que le système installé démarre réellement. Une ancienne copie du disque live ou une ancienne installation peut ne pas contenir le bureau actuel. Pour tester une installation à jour sans effacer l'installation à conserver, utiliser un **nouveau disque virtuel vide** comme cible.

Après connexion dans la console série, ces commandes aident à distinguer un problème de sélection du disque d'un échec du bureau :

```sh
cat /proc/cmdline
cat /data/log/boot.log
cat /data/log/errors.log
cat /data/log/desktop.log
cat /data/log/Xorg-failed.log
cat /run/ruxen-desktop-errors
dmesg | grep -i -E 'drm|virtio_gpu|framebuffer|fb0'
```

Sous QEMU sur le Mac : `RUXEN_GUI=1 scripts/run-qemu-disk.sh` ouvre une fenêtre ; `RUXEN_GUI=headless` + capture d'écran par le moniteur (voir l'en-tête du script).

Le service 06 attend que le processus du splash se termine avant de lancer le setup graphique. Celui-ci s'affiche même si le clavier n'est pas encore énuméré. Dans UTM, vérifier **Réglages > Entrées : prise en charge du bus USB 3.0** et cliquer dans la fenêtre de la VM pour capturer le clavier. Le setup détecte les claviers USB ou VirtIO arrivés après son démarrage. Si aucun clavier n'apparaît, la page affiche un message d'attente. Le port série reste utilisable : voir `userland/setup/README.md` pour envoyer des touches au FIFO `/run/ruxen-setup-input` depuis le shell, sans lui retirer son tty.

Sous QEMU, les modes `RUXEN_GUI=1` et `RUXEN_GUI=headless` ajoutent un contrôleur XHCI et un clavier USB virtuel. En mode headless, le moniteur sur `${RUXEN_MON:-/tmp/ruxen-mon.sock}` accepte par exemple `sendkey down` ou `sendkey ret` pour tester la saisie et `screendump /tmp/ruxen.ppm` pour capturer l'écran.

## Dépannage de l’écran noir / « Display output is not active »

1. Éteindre la VM. Dans **Réglages → Affichage**, choisir **virtio-ramfb** avec le noyau reconstruit : son GPU VirtIO est pris en charge par `CONFIG_DRM_VIRTIO_GPU=y`, et `CONFIG_DRM_FBDEV_EMULATION=y` expose `/dev/fb0` au splash. **virtio-gpu-pci** est une autre option avec ce noyau. Si le noyau n’a pas encore été reconstruit, essayer **ramfb** seul, si UTM le propose : il peut afficher le framebuffer UEFI sans pilote virtio-gpu invité, mais ce repli dépend du firmware et de la configuration UTM.
2. Reconstruire **d’abord le noyau, puis l’image**, et remplacer le disque de la VM par la nouvelle `images/os.img` : UTM garde une copie de l’ancien disque. Vérifier que **Boot UEFI** reste coché.
3. Garder **Série → TCP serveur, port 4555**, puis ouvrir `nc 127.0.0.1 4555`. Dans le shell Ruxen, consulter `cat /data/log/messages` et `dmesg | grep -i -E 'fb|drm|efi'`. Chercher `virtio_gpu`, `simpledrm` ou `efifb`, ainsi que la création de `fb0`. Si aucun framebuffer n’apparaît, vérifier le périphérique d’affichage et l’initialisation GOP/UEFI. Si les messages montrent l’ancien noyau, vérifier le disque attaché à la VM.

La ligne GRUB garde `console=ttyAMA0` : `console=tty0` n’est pas nécessaire pour écrire dans `/dev/fb0`, et l’ajouter après la console série ferait de l’écran la console par défaut de `/dev/console`. La connexion série sur `ttyAMA0` et les journaux dans `/data/log/messages` restent ainsi disponibles.

## Démarrage dans « UEFI Interactive Shell v2.2 »

Si UTM ouvre le Shell UEFI au lieu de GRUB, patienter : le firmware lance automatiquement `startup.nsh`, placé à la racine de l’ESP. Ce script cherche `\EFI\BOOT\BOOTAA64.EFI` sur FS0 à FS3 et lance GRUB.

Si le script ne démarre pas, saisir manuellement dans le Shell :

```text
FS0:
\EFI\BOOT\BOOTAA64.EFI
```

Dans les réglages UTM, vérifier que `os.img` est attaché comme **disque VirtIO** (pas comme CD/DVD) et que **Boot UEFI** est coché. Si UTM affiche encore « Taille 66,9 Mo », remplacer le disque de la VM par la nouvelle image (~1 Go) et vérifier qu’il n’y a pas un petit disque vide ajouté en plus.

## Réglages de performance

Pour tester la réactivité, allouer au moins **2 CPU** et **2 Go de RAM** à la VM, activer l'accélération **HVF** si UTM la propose, et choisir un affichage proche de **1280×800**. Éviter le mode Retina 2× pour le diagnostic : doubler largeur et hauteur multiplie par quatre les pixels à dessiner et à copier vers `simpledrm`. Le rendu framebuffer de Ruxen n'utilise pas OpenGL ; il n'est pas utile de l'activer uniquement pour ce splash ou ce setup.

Le splash et le setup rendent les grands framebuffers en interne à demi-résolution quand les deux dimensions dépassent 1080 pixels. Les contours sont alors agrandis par duplication de pixels ; baisser la résolution UTM reste préférable. `boot.log` inclut désormais les temps `/proc/uptime` d'init, du lancement des services et du premier affichage du setup. Le noyau avec `CONFIG_RAID6_PQ_BENCHMARK` désactivé exige une reconstruction du noyau ; `quiet loglevel=3` et les optimisations userland exigent une nouvelle image.

Pstore/ramoops : le noyau inclut `CONFIG_PSTORE_RAM`, mais une région mémoire persistante réservée est encore nécessaire pour obtenir des traces après panique. Aucune adresse physique n'est imposée ici, car elle doit être validée pour la machine UTM. Au boot suivant, `/etc/save-pstore` tente de monter pstore et copie localement les traces disponibles vers `/data/log/pstore-*` (ou `/run` sans `/data`).
