<p align="center">
  <img src="userland/desktop/assets/ruxen-logo-256.png" width="128" alt="Logo Ruxen : tête de félin bleu et violet / Ruxen logo: blue and purple feline head">
</p>

<h1 align="center">Ruxen OS</h1>

<p align="center">
  Un système d'exploitation de bureau complet, construit de zéro :<br>
  son propre démarrage, son propre bureau, ses propres applications,<br>
  <b>et désormais son propre noyau, Ruxen Native.</b> Le développement de la version Linux est arrêté.<br><br>
  <i>A complete desktop operating system, built from scratch:<br>
  its own boot, its own desktop, its own apps,<br>
  <b>and now its own kernel, Ruxen Native.</b> Development of the Linux version has stopped.</i>
</p>

<p align="center">
  <b>Version 0.3 « Horizon »</b> · en développement actif · x86-64 et aarch64<br>
  <i><b>Version 0.3 "Horizon"</b> · under active development · x86-64 and aarch64</i>
</p>

## Ruxen OS en action · Ruxen OS in action

En 29 secondes, découvrez le bureau de Ruxen OS : ouvrez un dossier, parcourez les réglages de mise à jour et explorez l’îlot dynamique et le centre de contrôle. Les séquences du bureau ont été filmées dans le laboratoire Tour 5 ; le navigateur est présenté sous forme de prototype interactif.

> A 29-second look at the Ruxen OS desktop: open a folder, explore update settings, and discover the Dynamic Island and Control Center. The desktop footage was recorded in the Tour 5 lab; the browser is shown as an interactive prototype.

<p align="center">
  <a href="docs/media/ruxen-os-demo.mp4"><img src="docs/media/ruxen-os-demo.jpg" width="760" alt="Voir la démonstration de Ruxen OS (29 s) / Watch the Ruxen OS demo (29 s)"></a>
</p>

<p align="center">
  <a href="docs/media/ruxen-os-demo.mp4?raw=true"><b>Voir ou télécharger la vidéo (MP4) · Watch or download the video</b></a>
</p>

<p align="center">
  <img src="docs/captures/snap-split.png" width="760" alt="Bureau Ruxen : deux fenêtres côte à côte / Ruxen desktop: two windows side by side">
</p>

> **À propos de ce dépôt.** Le code publié ici est **une partie** de Ruxen, mise à jour régulièrement. Plusieurs fonctionnalités restent privées : la suite Ruxen Studio, les widgets du bureau, l'Îlot, l'Assistant, le nouvel explorateur Fichiers, les Réglages rapides, les applications `.rux`, la récupération de fichiers et le Tableau de confiance. **Le dépôt ne se construit donc pas tel quel.** Le travail avance sur des branches séparées, puis rejoint `main`. Pour le code complet (essai, collaboration, question), **contactez-moi** : ouvrez une [*issue*](https://github.com/rissembe/ruxen-os/issues) ou écrivez-moi depuis mon profil GitHub.
>
> > **About this repository.** The code published here is **part** of Ruxen, updated regularly. Several features remain private: the Ruxen Studio suite, desktop widgets, the Island, the Assistant, the new Files explorer, Quick Settings, `.rux` apps, file recovery and the Trust Board. **So the repository does not build as is.** Work happens on separate branches, then reaches `main`. For the full code (trial, collaboration, questions), **get in touch**: open an [issue](https://github.com/rissembe/ruxen-os/issues) or contact me through my GitHub profile.

## Pourquoi Ruxen · Why Ruxen

Ruxen n'est pas une distribution dérivée. Il a son propre :
> Ruxen is not a derived distribution. It has its own:

- **démarrage** : `init` maison, écran de démarrage animé ;
  > **boot**: homemade `init`, animated splash screen;
- **installateur** graphique : langue, clavier avec détection, Wi-Fi, fuseau horaire, chiffrement du disque ;
  > graphical **installer**: language, keyboard with detection, Wi-Fi, time zone, disk encryption;
- **format de paquets** `.rpk`, signé, et sa **Boutique** (paquets Ruxen et Flatpak) ;
  > signed `.rpk` **package format**, and its **Store** (Ruxen and Flatpak packages);
- **système de mise à jour** A/B avec retour arrière automatique (en cours) ;
  > A/B **update system** with automatic rollback (in progress);
- **bureau** : barre d'état, dock, lanceur, fenêtres ancrées à moitié d'écran par glisser, Paramètres complets ;
  > **desktop**: status bar, dock, launcher, drag-to-snap half-screen windows, full Settings;
- **applications natives** : Fichiers, Terminal, Navigateur Ruxen, Courrier, Notes, Calculatrice, Lecteur multimédia, Gestionnaire des tâches, Photos, Documents, Caméra…
  > **native apps**: Files, Terminal, Ruxen Browser, Mail, Notes, Calculator, Media Player, Task Manager, Photos, Documents, Camera…

Objectifs : rapide, léger (système installé ≈ 2,2 Go) et simple à utiliser, avec des textes clairs plutôt que du jargon.
> Goals: fast, light (installed system ≈ 2.2 GB) and easy to use, with clear wording instead of jargon.

## Captures · Screenshots

| | |
|---|---|
| <img src="docs/captures/launcher.png" alt="Lanceur / Launcher"> | <img src="docs/captures/settings-sombre.png" alt="Paramètres en mode sombre / Settings in dark mode"> |
| <img src="docs/captures/terminal.png" alt="Terminal"> | <img src="docs/captures/tasks.png" alt="Gestionnaire des tâches / Task Manager"> |
| <img src="docs/captures/language.png" alt="Installateur / Installer"> | |

## Nouvelle version, 13 décembre 2026 · New version, December 13, 2026

Ces captures montrent la nouvelle version du bureau Ruxen : verre liquide flouté, dock en trois styles (îlots, minimal avec aile, barre large), widgets détachables, Paramètres et nouvel explorateur Fichiers. **Cette version est préparée pour le noyau Ruxen Native.** J'ai arrêté le développement de la version construite autour du noyau Linux.
> These screenshots show the new version of the Ruxen desktop: blurred liquid glass, a dock in three styles (islands, minimal with wing, wide bar), detachable widgets, Settings and the new Files explorer. **This version is prepared for the Ruxen Native kernel.** I have stopped developing the version built around the Linux kernel.

**Le code publié dans ce dépôt n'est pas à jour** : il correspond à l'ancienne version Linux et le code de cette nouvelle version n'est pas publié. Pour l'essayer, collaborer ou poser une question, **contactez-moi** : ouvrez une [*issue*](https://github.com/rissembe/ruxen-os/issues) ou écrivez-moi depuis mon profil GitHub.
> **The code in this repository is not up to date**: it matches the former Linux version, and the code of this new version is not published. To try it, collaborate or ask a question, **get in touch**: open an [issue](https://github.com/rissembe/ruxen-os/issues) or contact me through my GitHub profile.

| | |
|---|---|
| <img src="docs/captures/decembre-13/bureau-verre-sombre.png" alt="Bureau en verre liquide, thème sombre / Liquid glass desktop, dark theme"> | <img src="docs/captures/decembre-13/bureau-verre-clair.png" alt="Bureau en verre liquide, thème clair / Liquid glass desktop, light theme"> |
| <img src="docs/captures/decembre-13/fichiers.png" alt="Explorateur Fichiers / Files explorer"> | <img src="docs/captures/decembre-13/parametres-apparence.png" alt="Paramètres, Apparence / Settings, Appearance"> |

<p align="center"><img src="docs/captures/decembre-13/dock-trois-styles.png" width="760" alt="Le dock en trois styles, sombre et clair / The dock in three styles, dark and light"></p>

## Ruxen aujourd'hui (décembre 2026) · Ruxen today (December 2026)

Voici où en est Ruxen, **en captures seulement** : le code de ces nouveautés n'est pas publié ici (voir plus haut pour l'obtenir). Les captures du bureau, de Fichiers et des applications viennent du **vrai système installé** sur un disque virtuel x86-64, sans retouche.
> Here is where Ruxen stands, **in screenshots only**: the code of these new features is not published here (see above to get it). The desktop, Files and app screenshots come from the **real installed system** on an x86-64 virtual disk, unedited.

<img src="docs/captures/connexion.png" width="760" alt="Écran de connexion de Ruxen / Ruxen login screen: date, time, avatar and password field over the wallpaper">

**L'Îlot.** La barre du haut a maintenant une zone dynamique au centre. Discrète, elle montre l'heure ou ce qui est en cours (musique, minuteur…). Ouverte, elle donne accès à quatre volets :
> **The Island.** The top bar now has a dynamic area in the center. Collapsed, it shows the time or what is going on (music, timer…). Expanded, it opens four panels:
- **Musique** : lecture, sortie audio ;
  > **Music**: playback, audio output;
- **Ma journée** : prochain rendez-vous, minuteur de concentration, météo ;
  > **My day**: next appointment, focus timer, weather;
- **Étagère** : des fichiers gardés sous la main pour les partager ou les envoyer vers un autre appareil ;
  > **Shelf**: files kept at hand to share them or send them to another device;
- **Actions** : les réglages rapides.
  > **Actions**: quick settings.

| | |
|---|---|
| <img src="docs/captures/ilot-musique.png" alt="Îlot ouvert sur le volet Musique / Island open on the Music panel"> | <img src="docs/captures/ilot-journee.png" alt="Îlot ouvert sur le volet Ma journée / Island open on the My day panel"> |

**Fichiers, entièrement redessiné.** Il s'ouvre sur votre dossier personnel en grandes icônes, avec un chemin cliquable, le tri, l'affichage et la recherche ; à gauche les favoris, les espaces et les emplacements ; en bas le nombre d'éléments et la place disponible. Il existe en clair et en sombre, et se range à moitié d'écran.
> **Files, fully redesigned.** It opens on your home folder with large icons, a clickable path, sorting, view options and search; favorites, spaces and locations on the left; item count and free space at the bottom. It comes in light and dark, and snaps to half the screen.

**Assistant.** Une IA **locale** : rien ne quitte l'ordinateur, et elle ne lance rien sans votre accord. Vous pouvez lui demander de résumer un PDF, d'expliquer une erreur ou de ranger un dossier. Elle s'ouvre partout avec <kbd>Super</kbd>+<kbd>A</kbd>.
> **Assistant.** A **local** AI: nothing leaves the computer, and it runs nothing without your consent. Ask it to summarize a PDF, explain an error or tidy a folder. It opens anywhere with <kbd>Super</kbd>+<kbd>A</kbd>.

| | |
|---|---|
| <img src="docs/captures/fichiers.png" alt="Nouvelle application Fichiers en mode sombre / New Files app in dark mode"> | <img src="docs/captures/assistant.png" alt="Assistant Ruxen : IA locale / Ruxen Assistant: local AI"> |

**Un bureau à votre main.** Le bureau se personnalise maintenant en profondeur :
> **A desktop that fits you.** The desktop can now be deeply customized:
- **widgets** posés sur le fond d'écran : calendrier, météo, état du système, tâches, lecture en cours, rendez-vous à venir ;
  > **widgets** on the wallpaper: calendar, weather, system status, tasks, now playing, upcoming appointments;
- **mode Personnaliser** : on ajoute, retire et déplace widgets et raccourcis d'un clic ou par glisser-déposer ;
  > **Customize mode**: add, remove and move widgets and shortcuts with a click or drag and drop;
- **Réglages rapides** depuis la barre du haut : Wi-Fi, Bluetooth, énergie, mode sombre, luminosité, volume ;
  > **Quick Settings** from the top bar: Wi-Fi, Bluetooth, power, dark mode, brightness, volume;
- de nouvelles applications : **Météo**, **Calendrier**, **Horloge**, **Calculatrice**, en clair et en sombre ;
  > new apps: **Weather**, **Calendar**, **Clock**, **Calculator**, in light and dark;
- des **Paramètres** réorganisés, avec la gestion des écrans.
  > reorganized **Settings**, with display management.

| | |
|---|---|
| <img src="docs/captures/bureau-widgets.png" alt="Bureau avec widgets / Desktop with widgets"> | <img src="docs/captures/personnaliser.png" alt="Mode Personnaliser / Customize mode"> |
| <img src="docs/captures/reglages-rapides.png" alt="Réglages rapides / Quick Settings"> | <img src="docs/captures/parametres-affichage.png" alt="Paramètres, Affichage / Settings, Display"> |
| <img src="docs/captures/meteo.png" alt="Application Météo / Weather app"> | <img src="docs/captures/calendrier.png" alt="Application Calendrier en mode sombre / Calendar app in dark mode"> |
| <img src="docs/captures/horloge.png" alt="Application Horloge / Clock app"> | <img src="docs/captures/calculatrice.png" alt="Application Calculatrice / Calculator app"> |

*Captures réelles du système installé (5 décembre 2026), en machine virtuelle x86-64. Aucune donnée inventée : sans connexion ni lieu enregistré, la météo invite simplement à ajouter un lieu.*
> Real screenshots of the installed system (December 5, 2026), in an x86-64 virtual machine. No made-up data: with no connection and no saved place, Weather simply asks you to add a place.

**Ruxen Studio (en préparation).** Une suite d'applications de bureautique et de création, natives et en français, qui sera proposée en deux éditions :
> **Ruxen Studio (in preparation).** A suite of native office and creative apps, which will come in two editions:
- **Ruxen** : le système seul ;
  > **Ruxen**: the system alone;
- **Ruxen Studio** : le système avec la suite.
  > **Ruxen Studio**: the system with the suite.

Elle comprend :
> It includes:
- **bureautique** : écrire, calculer, présenter ;
  > **office**: write, calculate, present;
- **image** : retouche, dessin ;
  > **image**: photo editing, drawing;
- **vidéo** : montage, effets ;
  > **video**: editing, effects;
- **son** : studio ;
  > **audio**: studio;
- **3D** : plans, volumes…
  > **3D**: plans, volumes…

La première application de la suite, **Écrire**, tourne déjà. Elle est encore en finition : la capture ci-dessous montre l'état réel, pas la maquette.
> The first app of the suite, **Write**, already runs. It is still being polished: the screenshot below shows its real state, not a mockup.

<img src="docs/captures/studio-ecrire.png" width="760" alt="Écrire, traitement de texte de Ruxen Studio / Write, the Ruxen Studio word processor">

*Capture réelle d'Écrire, compilée pour ARM64 et lancée en machine virtuelle. Les autres applications de la suite sont en cours de portage.*
> Real screenshot of Write, built for ARM64 and running in a virtual machine. The other apps of the suite are being ported.

> Ces captures et l'interface qu'elles montrent sont protégées : voir [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md) et [`TRADEMARKS.md`](TRADEMARKS.md).
> > These screenshots and the interface they show are protected: see [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md) and [`TRADEMARKS.md`](TRADEMARKS.md).

## Sur du vrai matériel · On real hardware

Ruxen OS a démarré **jusqu'au bureau sur un vrai PC portable x86-64** (décembre 2026), avec sa session et son dock. Ce premier essai s'est fait avec Secure Boot désactivé. Une version signée démarre déjà avec Secure Boot actif en machine virtuelle ; elle reste à essayer sur le PC.
> Ruxen OS booted **all the way to the desktop on a real x86-64 laptop** (December 2026), with its session and dock. This first trial ran with Secure Boot disabled. A signed version already boots with Secure Boot enabled in a virtual machine; it still has to be tried on the laptop.

## Ruxen Native : le noyau maison (en développement) · Ruxen Native: the homemade kernel (in development)

Ruxen OS passe sur **Ruxen Native**, un noyau écrit de zéro (aucune ligne de Linux), pour une version de Ruxen **entièrement autonome**. J'ai arrêté le développement de la version construite autour du noyau Linux ; le code Linux publié ici n'est plus mis à jour.
> Ruxen OS is moving to **Ruxen Native**, a kernel written from scratch (not a single line of Linux), for a **fully standalone** Ruxen. I have stopped developing the version built around the Linux kernel; the Linux code published here is no longer updated.

- **Indépendant** : sa propre interface d'appels système, en C, Rust et assembleur x86-64 ; démarrage UEFI ou BIOS.
  > **Independent**: its own system call interface, in C, Rust and x86-64 assembly; UEFI or BIOS boot.
- **Sûr par conception** : un programme ne reçoit que ce qu'on lui donne (*capabilities*) : un dossier, un hôte réseau, une sortie audio. Pas de `open(chemin)` ni de `socket()` ouverts à tous.
  > **Secure by design**: a program only gets what it is handed (capabilities): a folder, a network host, an audio output. No `open(path)` or `socket()` open to everyone.
- **Applications `.rux`** : un conteneur **signé (Ed25519)** dont le manifeste liste les autorités demandées ; il est vérifié avant toute exécution.
  > **`.rux` apps**: a **signed (Ed25519)** container whose manifest lists the requested authorities; it is verified before anything runs.
- **Déjà fonctionnel dans QEMU** : multiprocesseur, programmes en espace utilisateur, système de fichiers journalisé persistant, réseau complet (DHCP, DNS, TCP), pilotes SATA, NVMe, USB, cartes Intel, audio, clavier à 10 dispositions, bureau en espace utilisateur.
  > **Already working in QEMU**: SMP, user-space programs, persistent journaled filesystem, full networking (DHCP, DNS, TCP), SATA, NVMe, USB, Intel NIC and audio drivers, keyboard with 10 layouts, user-space desktop.
- **Compatibilité prévue** : des « personnalités » pour exécuter des applications Linux (réaliste à court terme), puis Windows et macOS (à l'étude).
  > **Planned compatibility**: "personalities" to run Linux apps (realistic in the short term), then Windows and macOS (under study).
- **Démarrage soigné** : au démarrage, aucun texte : on voit directement le logo Ruxen et tout se passe en arrière-plan, comme sur macOS ou Windows (le journal reste disponible avec `ruxen.verbose` ou sur le port série).
  > **Clean boot**: no text at startup: you see the Ruxen logo right away and everything happens in the background, like on macOS or Windows (the log is still available with `ruxen.verbose` or on the serial port).
- Attention, le noyau et son système tournent encore sur une machine virtuelle et n'ont pas encore été testés sur une vraie machine. Il n'y a pas encore d'accélération graphique ni de Wi-Fi, et le code de Ruxen Native n'est pas publié.
  > Note that the kernel and its system still run in a virtual machine and have not yet been tested on a real computer. There is no graphics acceleration or Wi-Fi yet, and the Ruxen Native code is not published.

| | |
|---|---|
| <img src="docs/captures/noyau-logo.png" alt="Ruxen Native au démarrage / Ruxen Native at boot"> | <img src="docs/captures/noyau-tests.png" alt="Ruxen Native : tests automatiques / Ruxen Native: automated tests"> |
| <img src="docs/captures/decembre-14/noyau-bureau.png" alt="Le bureau Ruxen sur Ruxen Native : fond, barre et dock / The Ruxen desktop on Ruxen Native: wallpaper, bar and dock"> | <img src="docs/captures/decembre-14/noyau-fenetres.png" alt="Fenêtres déplaçables sur Ruxen Native / Movable windows on Ruxen Native"> |

*Captures du noyau dans QEMU (14 décembre 2026) : le démarrage (directement le logo, tout se passe en arrière-plan), le journal des tests automatiques en mode verbeux (les lignes rouges sont des pannes de programmes provoquées exprès, que le noyau isole), puis le bureau Ruxen qui commence à tourner sur le noyau maison : fond, barre et dock officiels, et fenêtres que l'on déplace à la souris. Le rendu (polices, verre) n'est pas encore celui de la version Linux.*
> Kernel screenshots in QEMU (December 14, 2026): the boot (straight to the logo, everything in the background), the verbose automated test log (red lines are program crashes caused on purpose, which the kernel isolates), then the Ruxen desktop starting to run on the homemade kernel: official wallpaper, bar and dock, and windows you move with the mouse. The rendering (fonts, glass) does not yet match the Linux version.

Détails, état et limites : [`docs/noyau-natif.md`](docs/noyau-natif.md).
> Details, status and limits: [`docs/noyau-natif.md`](docs/noyau-natif.md).

## Essayer Ruxen · Trying Ruxen

Ruxen se construit dans Docker (environnement Linux) et se teste dans QEMU. Il n'y a pas encore d'image téléchargeable. Comme certaines parties ne sont pas publiées, les commandes ci-dessous **ne suffisent pas** à construire Ruxen à partir de ce dépôt ; pour une version complète, contactez-moi.
> Ruxen is built in Docker (Linux environment) and tested in QEMU. There is no downloadable image yet. Since some parts are not published, the commands below are **not enough** to build Ruxen from this repository; for a complete version, get in touch.

**Prérequis** : Docker Desktop (ou Docker sous Linux), QEMU avec le firmware UEFI aarch64 (`brew install qemu` sur Mac), Python 3, environ 40 Go libres.
> **Requirements**: Docker Desktop (or Docker on Linux), QEMU with the aarch64 UEFI firmware (`brew install qemu` on Mac), Python 3, about 40 GB free.

```bash
scripts/build-kernel.sh                 # noyau Linux (long, une seule fois) / Linux kernel (long, once)
scripts/build-desktop.sh                # bureau, applications et paquets .rpk / desktop, apps and .rpk packages
RUXEN_REUSE_PACKAGES=1 scripts/rebuild-all.sh   # image disque + initramfs / disk image + initramfs
RUXEN_GUI=1 scripts/run-qemu-disk.sh    # démarrer dans une fenêtre QEMU / boot in a QEMU window
```

Tests automatiques dans QEMU :
> Automated tests in QEMU:

```bash
python3 scripts/test-setup.py           # installateur / installer
python3 scripts/test-desktop.py         # installation complète + bureau / full install + desktop
```

> **Attention** : ne lancez aucun script sur un vrai disque. Les scripts n'écrivent que dans des fichiers image.
> > **Warning**: never run any script on a real disk. The scripts only write to image files.

## Organisation du dépôt · Repository layout

| Dossier / Folder | Contenu / Contents |
|---|---|
| `kernel/` | Configuration du noyau Linux (les sources sont téléchargées à la construction) · *Linux kernel configuration (sources are downloaded at build time)* |
| `native/` | Ruxen Native, le noyau maison *(non publié pour l'instant)* · *Ruxen Native, the homemade kernel (not published yet)* |
| `initramfs/` | `init` maison, installation, réseau, paquets, mises à jour · *homemade `init`, installation, networking, packages, updates* |
| `userland/desktop/` | Bureau, Paramètres et applications natives (C, GTK3) · *Desktop, Settings and native apps (C, GTK3)* |
| `userland/setup/` | Installateur graphique (framebuffer) · *Graphical installer (framebuffer)* |
| `userland/browser/` | Navigateur Ruxen (moteur Chromium via Electron) · *Ruxen Browser (Chromium engine via Electron)* |
| `userland/compat/` | Couche de compatibilité isolée pour les logiciels Linux existants · *Isolated compatibility layer for existing Linux software* |
| `server/` | Serveur de mises à jour · *Update server* |
| `scripts/` | Construction et tests, un script par étape · *Build and tests, one script per step* |
| `docs/` | Conception, décisions et notes de travail · *Design, decisions and notes* |

Feuille de route : [`PLAN.md`](PLAN.md). Architecture et choix : [`docs/`](docs/).
> Roadmap: [`PLAN.md`](PLAN.md). Architecture and choices: [`docs/`](docs/).

## Contribuer · Contributing

Les *issues* (bogues, idées, retours) sont ouvertes à tous. Les contributions de code se font pour l'instant **sur invitation**, après acceptation de l'accord de contribution ([`CLA.md`](CLA.md)). Lisez [`CONTRIBUTING.md`](CONTRIBUTING.md).
> Issues (bugs, ideas, feedback) are open to everyone. Code contributions are currently **by invitation**, after accepting the contributor agreement ([`CLA.md`](CLA.md)). Read [`CONTRIBUTING.md`](CONTRIBUTING.md). Contributions in English are welcome.

## Licence et droits · License and rights

© 2026 Russel (RC Tech). Résumé dans [`COPYRIGHT.md`](COPYRIGHT.md).
> © 2026 Russel (RC Tech). Summary in [`COPYRIGHT.md`](COPYRIGHT.md).

- **Code publié dans ce dépôt** : GNU General Public License v3.0 ou ultérieure ([`LICENSE`](LICENSE)). Vous pouvez l'utiliser, l'étudier, le modifier et le redistribuer, à condition que les versions modifiées restent sous la même licence, avec leur code source.
  > **Code published in this repository**: GNU General Public License v3.0 or later ([`LICENSE`](LICENSE)). You may use, study, modify and redistribute it, provided modified versions stay under the same license, with their source code.
- **Nom, logo et identité visuelle** (« Ruxen », le félin, l'Îlot, la palette, les icônes, les fonds d'écran, les sons) : réservés, voir [`TRADEMARKS.md`](TRADEMARKS.md). Un dérivé doit changer de nom et d'apparence.
  > **Name, logo and visual identity** ("Ruxen", the feline, the Island, the palette, icons, wallpapers, sounds): reserved, see [`TRADEMARKS.md`](TRADEMARKS.md). A derivative must change its name and look.
- **Captures, maquettes et visuels** : tous droits réservés, voir [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md).
  > **Screenshots, mockups and visuals**: all rights reserved, see [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md).
- **Non publiés** : le noyau Ruxen Native et les nouveautés présentées ci-dessus restent la propriété exclusive de leur auteur.
  > **Unpublished**: the Ruxen Native kernel and the new features shown above remain the exclusive property of their author.
- **Composants tiers** (noyau Linux, GTK…) : leurs propres licences, voir [`THIRD_PARTY.md`](THIRD_PARTY.md).
  > **Third-party components** (Linux kernel, GTK…): their own licenses, see [`THIRD_PARTY.md`](THIRD_PARTY.md).
