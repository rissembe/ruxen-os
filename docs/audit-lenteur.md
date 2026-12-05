# Audit de lenteur Ruxen OS sous UTM

## Mesures QEMU/HVF du 20 novembre 2026

Le lanceur `scripts/run-installer.sh` fixe HVF, CPU hôte, 2 vCPU, 2 Gio de RAM, ramfb et clavier USB. `python3 scripts/test-setup.py` a vérifié l'écran du wizard, le changement de sélection et le passage à l'écran clavier. À 800×600, 32 rendus après la première image donnent **3,36 ms en moyenne, p95 3,73 ms, maximum 4,33 ms**, calcul et copie framebuffer inclus. Ce ne sont pas des mesures de latence touche-écran ni de présentation par l'hôte. La première image prend 10,58 ms ; le wizard est affiché à 7,10 s d'uptime noyau, dont le splash volontaire de 6,5 s. Le temps firmware/GRUB n'est pas inclus dans cet uptime.

Le journal invité confirme `CPU implementer=0x61`, 2 CPU et environ 1951 Mio de mémoire visible. Selon `MemTotal - MemAvailable`, le système utilise environ 77 à 85 Mio sur deux essais. Cette estimation inclut le noyau et les services invités, pas la mémoire consommée par QEMU sur macOS. Passer à 8 Gio n'est donc pas nécessaire pour ce wizard dans cette configuration. La cause précise des lenteurs de la VM UTM de Russel n'est toujours pas mesurée.

Optimisation appliquée : les parties opaques des rectangles arrondis sont écrites directement, sans `hypotf` ni mélange alpha par pixel. Trois séries natives de 60 rendus complets chacune donnent des médianes de **6,36 → 2,71 ms à 1280×800**, et **47,15 → 21,61 ms à 4K**. Les 27 comparaisons (9 écrans × 3 résolutions) sont identiques pixel par pixel avant/après. Ces séries natives n'incluent pas le framebuffer et ne constituent pas une comparaison avant/après dans UTM.

Les 64 premières images du wizard consignent uniquement numéro d'écran, résolution et temps dans `/run/ruxen-setup-perf.log`, sans touches ni contenu des champs. Les captures et statistiques du test sont dans `build/setup-test/`, dont `metrics.json` et `serial.log`.

## Conclusion à vérifier en premier

La VM décrite dans `docs/utm.md` a été créée historiquement par **Émuler → Autre**. Cela ne prouve pas que TCG est actif : une VM QEMU a aussi l'option **QEMU → Use Hypervisor**. Mais l'absence d'HVF expliquerait une lenteur globale (noyau, splash, clavier et shell) que davantage de RAM ou de vCPU ne corrige pas. Le script QEMU manuel `scripts/run-qemu-disk.sh` emploie explicitement `-machine virt,accel=hvf -cpu host`, ce qui rend l'écart plausible. **Aucune capture des réglages UTM ni mesure comparative TCG/HVF de la VM de Russel n'est disponible.**

À vérifier dans la VM : `dmesg | grep 'Booting Linux'`, `grep -m1 -i 'CPU implementer' /proc/cpuinfo`, puis `cat /data/log/boot.log` (ou `/run/boot.log`). Sous Apple Silicon avec CPU hôte exposé, `0x61` est attendu ; `0x41` serait un indice fort d'un cœur ARM émulé. Ce n'est pas une preuve universelle : le modèle CPU est configurable. [Codes CPU Linux](https://github.com/torvalds/linux/blob/master/arch/arm64/include/asm/cputype.h). L'init signale **ACCÉLÉRATION ABSENTE : VM en émulation** seulement si QEMU est identifié par DMI, Device Tree (`linux,dummy-virt`/QEMU) ou l'OEM ACPI QEMU/BOCHS, et si l'implementer est connu et différent de `0x61`. Sans ces indices, le diagnostic reste silencieux et peut manquer une VM lente. Aucun matériel réel non Apple ne reçoit l'alerte sans indice QEMU.

Les réglages UTM et la nuance entre QEMU/HVF et Apple Virtualization sont dans `docs/utm.md`. Source UTM : [Use Hypervisor](https://docs.getutm.app/settings-qemu/qemu/), [architecture et CPU](https://docs.getutm.app/settings-qemu/system/).

## Classement des autres causes possibles

| Impact estimé | Cause et preuve dans le projet | Statut |
|---|---|---|
| Très élevé sur toute la VM | QEMU TCG au lieu d'HVF : la procédure historique choisit « Émuler », mais l'option QEMU n'a pas été contrôlée. | **Hypothèse principale, non mesurée sous UTM.** |
| Élevé pour le graphique | Un framebuffer Retina 2× a quatre fois plus de pixels physiques. `splash.c` et `setup.c` écrivent leurs rectangles vers `/dev/fb0` par `memcpy` de lignes ; même avec rendu interne à demi-résolution au-delà de 1080p, la copie physique reste coûteuse. | 4× est une conséquence géométrique ; débit framebuffer UTM **non mesuré**. |
| Moyen, délai visible fixe | `05-splash.svc` lance une animation de **6,5 s** ; `start-setup` attend d'abord **1 s**, puis boucle jusqu'à **14 s** de plus si le processus splash vit encore. Un setup affiché autour de 7–8 s peut être normal ; 15 s est la borne en cas de blocage. | Durées **lues dans le code**, pas chronométrées dans UTM. |
| Moyen si échecs répétés | `splash.c` tente d'ouvrir `/dev/fb0` jusqu'à 30 fois avec 100 ms entre essais si le nœud manque (jusqu'à ~3 s). Le service splash est non-`oneshot`, donc init continue pendant ce délai. | Borne **lue dans le code** ; existence précoce de `/dev/fb0` à vérifier. |
| Moyen pour le clavier | `setup.c` sonde `/dev/input` après `poll(..., 200)` : apparition d'un clavier reconnue en ≤~200 ms hors charge ; un événement d'un clavier déjà ouvert réveille `poll` immédiatement. Une touche redessine la zone de contenu et copie les lignes de cette zone. | Fréquence **lue dans le code** ; latence et coût UTM **non mesurés**. |
| Faible à moyen au boot | `10-boot.svc` est `oneshot`, mais `rcS` met le DHCP `udhcpc` en arrière-plan après `hostname` et `ifconfig`. Les services 15/16 syslog et 20 console suivent sans attendre le bail. `start-syslog` peut renommer `messages` si >1 Mio. | Chemin **vérifié statiquement** ; délai réel DHCP/syslog à lire dans `boot.log`. |
| Variable au boot | `init.c` monte `/proc`, `/sys`, `devtmpfs`, les tmpfs, l'overlay `/etc` et `/data` ext4. `21-pstore.svc` copie les traces éventuellement présentes. Un stockage hôte lent peut peser, mais aucune mesure de ces étapes séparées n'existe. | **Hypothèse**, à corréler avec les jalons d'uptime. |
| Faible sauf flux anormal | `console=ttyAMA0 quiet loglevel=3` garde les erreurs sur la série. `klogd` et `syslogd` écrivent les journaux ; un flot d'erreurs ou un terminal série lent peut gêner. | Cmdline et services **vérifiés** ; débit de logs **non mesuré**. |
| Aucun au boot | `mke2fs` apparaît dans `scripts/build-image.sh` pour construire les partitions de l'image, **pas** dans les scripts lancés au démarrage. | **Exclu par lecture du code.** |

## Mesures disponibles et limites

Les seuls temps chiffrés précédents proviennent de `--bench` natif sur le Mac, **sans écriture framebuffer et sans UTM**. Ils montraient un gain du cache de fond et du rendu partiel, mais ne permettent pas de diagnostiquer la VM de Russel. Le nouveau `boot.log` indique l'uptime à l'entrée d'init, au lancement des services et après le premier affichage du setup ; il donne des jalons, pas un profil CPU. Le journal n'a pas encore été recueilli sur la VM lente.

Ordre de diagnostic recommandé : 1) vérifier **Use Hypervisor** et le CPU implementer ; 2) noter la résolution de `/dev/fb0` (`cat /sys/class/graphics/fb0/virtual_size` si disponible) et retester à 1280×800 ; 3) comparer les jalons de `boot.log` avec et sans écran Retina ; 4) chercher un flot d'erreurs avec `dmesg` et `/data/log/messages`. Ne changer le noyau ou le rendu qu'après ces relevés.
