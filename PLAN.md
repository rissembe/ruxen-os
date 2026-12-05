# Ruxen OS — Plan général

Objectif : un OS léger et fluide construit directement sur le noyau Linux (pas une dérivée de distribution),
avec son propre init, son terminal, son système d'extensions, puis plus tard une version FreeBSD (propriétaire,
RC Tech) et un noyau écrit en Rust.

Licences : le noyau Linux et les composants tiers conservent leurs licences. Les composants indépendants de Ruxen auront une politique distincte, avec contributions choisies et protection de l’identité souhaitées par Russel. Linux n’impose pas l’ouverture de toute la distribution ; voir `docs/licences-et-identite.md`. Aucun engagement de publication générale n’est pris à ce stade.

## Environnement de travail (important)
- Machine hôte : Mac Apple Silicon (arm64).
- Le noyau se compile dans une VM/conteneur Linux, pas sous macOS.
- QEMU sur Apple Silicon : cible **aarch64 + accélération HVF** = rapide pour itérer (Phase 1).
- Cible **x86_64** (PC Windows/UEFI) = compilation croisée + QEMU en émulation (lent). À valider plus tard,
  puis sur vrai matériel via clé USB.

## Phase 1 — Noyau + init minimal + shell, bootable sous QEMU  (terminée)
1. [x] Choisir la version du noyau (LTS) et télécharger les sources dans `kernel/`.
2. [x] Configurer (`defconfig` puis `menuconfig`) : minimal, console série, devtmpfs, initramfs.
3. [x] Compiler le noyau (aarch64) → `images/Image`.
4. [x] Écrire un **init** minimal (`initramfs/init`, en C statique ou shell) : monter /proc /sys /dev, afficher un message, lancer un shell.
5. [x] Userland minimal : BusyBox statique (temporaire) ou musl + outils maison.
6. [x] Construire l'initramfs (cpio.gz) → `images/initramfs.cpio.gz`.
7. [x] Script `scripts/run-qemu.sh` : démarre noyau + initramfs, shell interactif.
8. [x] Critère de réussite : le système boote sous QEMU en quelques secondes et donne un shell.

## Phase 2 — Vrai système de fichiers, réseau, image disque  (en cours)
- [x] Image disque `images/os.img` (GPT + ESP FAT32 + racine ext4) : `scripts/build-image.sh` (dans Docker).
- [x] Bootloader UEFI : GRUB EFI arm64 (choix retenu pour la ligne de commande fiable) ; lancement : `scripts/run-qemu-disk.sh`.
- [x] Système de fichiers racine ext4 monté en lecture/écriture ; arrêt/redémarrage propres de l'init.
- [x] Racine en lecture seule (ro) + overlay volatile sur /etc + tmpfs (/run /tmp /var) + partition persistante /data (`ruxen-data`, ext4).
- [x] Réseau DHCP (udhcpc, `initramfs/etc/rcS`, DNS vérifié sous QEMU).
- [x] Login : getty + login sur la console série, mots de passe SHA-512 fournis au build (`RUXEN_PASSWORD`, `RUXEN_ROOT_PASSWORD`, voir `docs/connexion.md`) ; sans mot de passe = console de dev.
- [ ] Horloge NTP (BusyBox sans ntpd : voir `docs/phase2-utilisateurs-horloge.md`).
- [x] Init à services : `/etc/services.d/*.svc` (oneshot, respawn, tty), redémarrage automatique, arrêt propre.
- [x] Test sous UTM : boot, réseau et racine ro vérifiés (procédure : `docs/utm.md`).

## Phase 3 — Affichage et terminal maison
- Écran de démarrage animé sur le framebuffer (`userland/splash/ruxen-splash.c`) : fait, vérifié sous QEMU (efifb 800x600) ; à tester sous UTM.
- Identité visuelle : logo, démarrage, installateur (maquette n°1 : `docs/design/ruxen-installateur.html`, à itérer).
- [x] Première refonte GTK du bureau (Fichiers/Paramètres) et de l'écran de connexion ; démarrage de session vérifié sous QEMU.
- [x] Compilation intermédiaire de la refonte Fichiers et image arm64 ; installation, connexion, terminal, HTTPS et création de dossier vérifiés le 21 novembre (voir `docs/bureau-2026-11-21.md`).
- Compositeur Wayland (base wlroots).
- Applications préinstallées dans l'image, utilisables hors ligne (comme Ubuntu) : Firefox, VLC, LibreOffice (Writer/Calc/Impress), gestionnaire de fichiers, lecteur PDF. Outils maison légers : calculatrice, terminal, paramètres, éditeur de texte, visionneuse d'images. Extras facultatifs téléchargeables (GIMP, Thunderbird…). **Plafond de l'image installée : 5-6 Go** ; OS léger et rapide (racine squashfs zstd en lecture seule, firmware et modules élagués).
- Installateur graphique : wizard en 10 écrans (langue, clavier, réseau/Wi-Fi, disque, compte, applications, apparence, résumé, installation, fin) ; maquette `docs/design/ruxen-installateur.html`.
- [x] Installation réelle sur un second disque virtuel : build arm64, installation QEMU, boot cible, login UID 1000 et accès au dossier personnel vérifiés. Essai manuel UTM encore à faire.
- [x] Recherche actualisée des destinations admissibles, support live masqué, sélection à la souris, résumé puis bouton Installer sans saisie de confirmation ; parcours graphique complet testé sur deux cibles virtuelles.
- [x] Terminal GTK/VTE avec pseudo-terminal devpts, shell Bash si disponible, exécution de commandes depuis le clavier vérifiée en VM.
- Environnement léger et fluide.

## Phase 4 — Système d'extensions
- Format d'extension, gestionnaire d'extensions, API, sandboxing.

## Phase 5 — Installation, mises à jour, matériel réel
- Installateur, mises à jour atomiques (A/B).
- Compatibilité x86_64 UEFI, Secure Boot (shim signé ou désactivation).
- Firmwares (linux-firmware), tests sur vraies machines.
- Journaux : boot, crash, erreurs, système et installation dans `/data/log/` (fait, voir `docs/journaux-et-rapports.md`) ; reste pstore pour les panics du noyau et l'envoi vers l'équipe, **seulement avec le consentement de l'utilisateur**.
- Wi-Fi (wpa_supplicant ou iwd) pour télécharger les mises à jour du système et de Ruxen ; canal de mises à jour du projet (voir `docs/phase3-wifi-apps-mises-a-jour.md`).
- Test sur clé USB (voir ci-dessous).

## Test sur clé USB (plus tard)
- Toujours tester d'abord l'image sous QEMU.
- Sous macOS : `diskutil list` pour identifier la clé, `diskutil unmountDisk /dev/diskN`, puis `sudo dd if=os.img of=/dev/rdiskN bs=4m`.
- Vérifier DEUX fois l'identifiant du disque avant d'écrire (risque d'effacer un mauvais disque).
- Ne pas redémarrer le serveur : tester sur un autre PC ou rester sur QEMU.

## Feuille de route long terme
1. Linux (ce projet) → version 0.1 publique sur GitHub.
2. FreeBSD → version propriétaire RC Tech.
3. Noyau maison en Rust (OSDev), en parallèle, à petite dose.

## Lot système, 21 novembre 2026

- [x] Code local : `sudoers` pour wheel/sudo, adhésion de l'utilisateur installé, environnement VTE, persistance Ethernet, wrapper et outil de diagnostic. Syntaxe des scripts et de `ruxen-run.c` vérifiée.
- [ ] Build Docker arm64, validation `visudo -c` effective et essais QEMU du terminal, réseau, Wi-Fi et diagnostic.
- [ ] Raccorder `ruxen-run` au dock et au lanceur après le travail d'interface en parallèle.
- [ ] Capture globale des crashs hors wrapper (`core_pattern`) et transport avec opt-in explicite.

## Lot apps, 21 novembre 2026

- [x] Moteur d'expressions de la calculatrice séparé du GTK ; tests natifs réussis (priorités, fonctions, erreurs).
- [x] Syntaxe des scripts de création de fichiers et du lanceur Chromium vérifiée avec `sh -n`.
- [x] Compilation Docker arm64 des nouveaux binaires et paquets, puis essais QEMU (test complet du 21 nov., soir).
- [x] Fenêtres d'un seul bloc : picom arrondit et ombre la fenêtre entière, GTK sans marge ni coins ; colonne latérale jusqu'en haut (Fichiers, Paramètres).
- [x] Barres de progression réelles : installation (espace écrit sur la cible) et démarrage (`/run/ruxen-boot-progress`).
- [x] Animation façon Mbolo au démarrage, à l'ouverture de session et au déverrouillage (`ruxen-welcome`).
- [x] Boutique : 32 applis avec logos Flathub embarqués (`scripts/fetch-store-icons.sh`), catégories et fiches.
- [x] Navigateur Chromium vérifié dans QEMU : interface en français, uBlock Origin Lite installé par politique (MV2 refusé par Chromium 156), Web Store, clic droit → Inspecter, F12 (test `RUXEN_TEST_CHROMIUM=1`).
- [x] Coins et boutons uniformes : thème GTK Ruxen sans cadre (toutes variantes de `decoration`), glyphes communs `Ruxen/scalable/actions/window-*-symbolic.svg`, boutons 40×30 rayon 6 ; vérifié dans QEMU (Terminal, Fichiers, navigateur).
- [x] Navigateur Ruxen (`userland/browser/`, Electron 45 / moteur Chromium) remplace Chromium rebadgé : interface propre (rail d'onglets verticaux, Espaces, palette Ctrl+K, écran partagé, pages internes `ruxen://`), extensions Chrome Web Store, bloqueur Ghostery intégré, outils de développement intégrés, clic droit complet en français ; vérifié dans QEMU (`RUXEN_TEST_NAVIGATEUR=1`).
- [ ] Navigateur : installer une vraie extension (ChatGPT, Claude) depuis le Web Store et vérifier ses fenêtres ; Qt/VLC et fenêtres Openbox restent hors du thème uniforme.
- [ ] Gestionnaire de fichiers : aperçu, annulation Ctrl+Z et onglets codés ; compilation et essais graphiques à vérifier.
- [ ] Store : installation/désinstallation .rpk signés et Flatpak codées ; compilation et essais réels à vérifier.

- [x] Syntaxe `sh -n` du gestionnaire `ruxen-pkg` après ajout de `remove` vérifiée.

## Grand chantier, 30 novembre 2026

Vérifié dans QEMU (`scripts/test-desktop.py`, installation neuve puis `--reuse`) :

- [x] Multitâche : glisser une fenêtre vers un bord = moitié d'écran (XInput2), assistant de partage pour l'autre moitié, Super+flèches.
- [x] Lanceur ouvert et fermé par le même bouton.
- [x] Gestionnaire des tâches (`ruxen-tasks`, Ctrl+Maj+Échap).
- [x] Paramètres : Apparence (mode sombre, accent), Polices, Clavier, Multitâche, Stockage, Applications par défaut, Wi-Fi.
- [x] Terminal : invite en couleur, titre stable, Ctrl+Maj+C/V ; commandes `apt`/`apt-get` par la couche Debian isolée (`ruxen-compat`).
- [x] Réseau : Wi-Fi bout en bout avec `mac80211_hwsim` (scan, connexion WPA2, adresse IP, oubli puis retour sur Ethernet avec Internet), menu rapide de la barre, VPN WireGuard/OpenVPN et Tor codés.
- [x] Noyau : pilotes Wi-Fi (Realtek, Atheros, Broadcom, Intel, MediaTek), Bluetooth, WireGuard, nftables, `USER_NS` ; micrologiciels 177 Mo.
- [x] Lecteur audio/vidéo natif (`ruxen-media`, GStreamer).
- [x] Calendrier et menu réseau de la barre en fenêtres déroulantes (plus de coupure à 34 px).
- [x] Installateur v2 : 8 étapes (langue, clavier avec détection, réseau/Wi-Fi, fuseau, disque, compte avec avatar, résumé, installation) ; `scripts/test-setup.py` réussi (rendu 9 ms en moyenne), installation neuve + bureau complet réussis (`test-desktop.py`, 1er déc.). Fuseaux (tzdata) et 14 langues (locales) dans l'image.
- [ ] Installateur : écrire « العربية » au lieu de « Arabe » (police à vérifier), vraie case à cocher pour la connexion automatique.
- [ ] Navigateur v2 : coder depuis la maquette `docs/design/navigateur-v2.html`.
- [ ] Gestionnaire des tâches : signaux vers les processus des autres comptes via `ruxen-admin` ; unités de taille en français.
- [ ] Test `RUXEN_TEST_APT=1` (installation réelle d'un paquet Debian avec réseau).

## Chantier 2, 1er décembre 2026 — version 0.3 « Horizon »

- [ ] Régime de taille : liens physiques de Mesa (−950 Mo), copie d'Electron en double retirée (−280 Mo), Firefox déplacé vers la Boutique (−260 Mo), compilateur retiré du runtime (−28 Mo). Cible : système installé ≤ 3 Go, image d'installation ≤ 2 Go.
- [ ] Thèmes complets (9) et 10 nouveaux fonds d'écran vectoriels (`scripts/gen-wallpapers.py`).
- [ ] Version 0.3 « Horizon » (`/etc/os-release`, page Système).
- [ ] Page Confidentialité : caméra, micro, localisation, utilisation en cours, autorisations par application.
- [ ] Commandes du terminal et `sudo` : inventaire `scripts/test-commands.sh` dans QEMU, puis compléments.
- [ ] Ruxen Update : système A/B compressé, serveur, `sudo ruxen-update`, retour arrière.
- [ ] Installateur : chiffrement du disque avec phrase secrète.
- [ ] Photos (visionneuse + retouche), Vidéo (montage simple), Documents (PDF, Word, OpenDocument), Caméra.
- [ ] Utilitaire de disque, coffres chiffrés, volumes VeraCrypt.
- [ ] Noyau : chiffrement, squashfs, exFAT/NTFS, webcams, KVM.
- [ ] Assistant IA natif, IA locale optionnelle, page Intelligence artificielle.
- [ ] Machines virtuelles.
- [ ] Associations de fichiers : double-clic sur une photo, une vidéo, un PDF ou un document Word (raccordé dans `mimeapps.list`, reste à vérifier dans QEMU).
- [ ] Tour 2 (1er déc. après-midi) : format A/B raccordé à la construction ; `ruxen-admin update` complété, moteurs disque testés, Forge ouverte avec Mesa ; Paramètres « Mise à jour », « Disques », « Intelligence artificielle », service confidentialité, confirmation de démarrage, applications de la Boutique dans `/data/apps/rpk`, `ruxen-desktop --set-wallpaper`.
- [x] Tour 3 (1er déc. soir, testé dans QEMU) : Cartes devient une application native signée `Cartes.rxapp` (construite avec la clé en secret Docker) ; Ruxen Temps (versions de fichiers), Réparer Ruxen et l'assistant « Récupérer mes fichiers » raccordés : Paramètres « Sauvegarde » et « Réparer », clic droit « Versions précédentes… », veille de sauvegarde et proposition de migration au premier démarrage ; Montage vidéo entièrement refait puis fini ; assistant IA (Super+A) et machines virtuelles ; Tableau de confiance et verbes `repair`, `disk mount-readonly`, `light zram`, `trust` ; pages Paramètres isolées les unes des autres ; noms de logiciels tiers retirés de l'interface. Reste : `CONFIG_ZRAM=y` (recompilation du noyau), paquet Mesa de la Forge à intégrer.
- [ ] Hébergement public du serveur de mises à jour.
- [ ] Ruxen à part entière : traces Debian visibles retirées (`/etc/skel`, debconf, motd dynamique) ; plan de la Forge Ruxen dans `docs/base-ruxen.md` (premier composant : Mesa sans LLVM, −130 Mo).
- [x] Logo félin (adopté le 1er déc.) : bureau, README, écran de démarrage et en-tête de l'installateur (`scripts/gen-logo.sh`). Accent par défaut : ambre conservé.
