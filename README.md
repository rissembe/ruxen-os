<p align="center">
  <img src="userland/desktop/assets/ruxen-logo-256.png" width="128" alt="Logo Ruxen : tête de félin bleu et violet / Ruxen logo: blue and purple feline head">
</p>

<h1 align="center">Ruxen OS</h1>

<p align="center">
  Je construis un système d'exploitation de bureau complet, de zéro :<br>
  son démarrage, son bureau, ses applications,<br>
  <b>et maintenant son propre noyau, Ruxen Native.</b> J'ai arrêté la version Linux.<br><br>
  <i>I'm building a complete desktop operating system from scratch:<br>
  its boot, its desktop, its apps,<br>
  <b>and now its own kernel, Ruxen Native.</b> I've stopped the Linux version.</i>
</p>

<p align="center">
  <b>Version 0.3 « Horizon »</b> · en développement · x86-64 et aarch64<br>
  <i><b>Version 0.3 "Horizon"</b> · in development · x86-64 and aarch64</i>
</p>

## Ruxen OS en action · Ruxen OS in action

Une petite vidéo de 29 secondes : j'ouvre un dossier, je passe dans les réglages de mise à jour, puis je montre l'îlot et le centre de contrôle. Le bureau a été filmé sur ma machine de test ; le navigateur, lui, est encore un prototype.

> A short 29-second video: I open a folder, go through the update settings, then show the island and the control center. The desktop was filmed on my test machine; the browser is still a prototype.

<p align="center">
  <a href="docs/media/ruxen-os-demo.mp4"><img src="docs/media/ruxen-os-demo.jpg" width="760" alt="Voir la démonstration de Ruxen OS (29 s) / Watch the Ruxen OS demo (29 s)"></a>
</p>

<p align="center">
  <a href="docs/media/ruxen-os-demo.mp4?raw=true"><b>Voir ou télécharger la vidéo (MP4) · Watch or download the video</b></a>
</p>

<p align="center">
  <img src="docs/captures/snap-split.png" width="760" alt="Bureau Ruxen : deux fenêtres côte à côte / Ruxen desktop: two windows side by side">
</p>

> Ce dépôt ne contient qu'une partie de Ruxen, que je mets à jour de temps en temps. Beaucoup de choses restent privées pour l'instant : la suite Ruxen Studio, les widgets, l'Îlot, l'Assistant, le nouveau Fichiers, les Réglages rapides, les applications `.rux`, la récupération de fichiers et le Tableau de confiance. Du coup, le dépôt ne se construit pas tel quel. Si vous voulez le code complet pour l'essayer, collaborer ou juste poser une question, écrivez-moi : ouvrez une [*issue*](https://github.com/rissembe/ruxen-os/issues) ou passez par mon profil GitHub.
>
> > This repository only holds part of Ruxen, which I update from time to time. A lot is still private for now: the Ruxen Studio suite, widgets, the Island, the Assistant, the new Files, Quick Settings, `.rux` apps, file recovery and the Trust Board. So the repository doesn't build as is. If you want the full code to try it, collaborate or just ask a question, reach out: open an [issue](https://github.com/rissembe/ruxen-os/issues) or go through my GitHub profile.

## Pourquoi Ruxen · Why Ruxen

Ruxen n'est pas une distribution de plus basée sur une autre. Tout est fait maison :
> Ruxen isn't yet another distribution based on another one. Everything is homemade:

- le **démarrage**, avec mon propre `init` et un écran de démarrage animé ;
  > the **boot**, with my own `init` and an animated splash screen;
- l'**installateur** graphique : langue, clavier (détecté tout seul), Wi-Fi, fuseau horaire, chiffrement du disque ;
  > the graphical **installer**: language, keyboard (detected automatically), Wi-Fi, time zone, disk encryption;
- les **paquets** `.rpk`, signés, et la **Boutique** qui installe aussi des Flatpak ;
  > signed `.rpk` **packages**, and the **Store**, which also installs Flatpaks;
- les **mises à jour** A/B, qui reviennent en arrière toutes seules si quelque chose casse (j'y travaille encore) ;
  > A/B **updates**, which roll back on their own if something breaks (still working on it);
- le **bureau** : barre d'état, dock, lanceur, fenêtres qu'on glisse sur un bord pour les mettre à moitié d'écran, Paramètres complets ;
  > the **desktop**: status bar, dock, launcher, windows you drag to an edge to snap them to half the screen, full Settings;
- les **applications** : Fichiers, Terminal, Navigateur, Courrier, Notes, Calculatrice, Lecteur multimédia, Gestionnaire des tâches, Photos, Documents, Caméra…
  > the **apps**: Files, Terminal, Browser, Mail, Notes, Calculator, Media Player, Task Manager, Photos, Documents, Camera…

Ce que je veux : un système rapide, léger (environ 2,2 Go une fois installé) et simple, avec des mots clairs plutôt que du jargon.
> What I want: a fast, light system (about 2.2 GB once installed) that's simple to use, with clear words instead of jargon.

## Captures · Screenshots

| | |
|---|---|
| <img src="docs/captures/launcher.png" alt="Lanceur / Launcher"> | <img src="docs/captures/settings-sombre.png" alt="Paramètres en mode sombre / Settings in dark mode"> |
| <img src="docs/captures/terminal.png" alt="Terminal"> | <img src="docs/captures/tasks.png" alt="Gestionnaire des tâches / Task Manager"> |
| <img src="docs/captures/language.png" alt="Installateur / Installer"> | |

## Nouvelle version, 13 décembre 2026 · New version, December 13, 2026

Voici la nouvelle version du bureau : du verre flouté partout, un dock en trois styles (îlots, minimal avec une aile, barre large), des widgets qu'on peut détacher, les Paramètres et le nouveau Fichiers. Je l'ai préparée pour mon noyau Ruxen Native, et j'ai arrêté de développer la version basée sur Linux.
> Here is the new version of the desktop: blurred glass everywhere, a dock in three styles (islands, minimal with a wing, wide bar), widgets you can detach, Settings and the new Files. I prepared it for my Ruxen Native kernel, and I've stopped developing the Linux-based version.

Le code de ce dépôt n'est donc plus à jour : c'est celui de l'ancienne version Linux, et je n'ai pas publié celui de la nouvelle. Si vous voulez l'essayer, collaborer ou poser une question, écrivez-moi : ouvrez une [*issue*](https://github.com/rissembe/ruxen-os/issues) ou passez par mon profil GitHub.
> So the code in this repository is no longer up to date: it's the old Linux version, and I haven't published the new one. If you want to try it, collaborate or ask a question, reach out: open an [issue](https://github.com/rissembe/ruxen-os/issues) or go through my GitHub profile.

| | |
|---|---|
| <img src="docs/captures/decembre-13/bureau-verre-sombre.png" alt="Bureau en verre liquide, thème sombre / Liquid glass desktop, dark theme"> | <img src="docs/captures/decembre-13/bureau-verre-clair.png" alt="Bureau en verre liquide, thème clair / Liquid glass desktop, light theme"> |
| <img src="docs/captures/decembre-13/fichiers.png" alt="Explorateur Fichiers / Files explorer"> | <img src="docs/captures/decembre-13/parametres-apparence.png" alt="Paramètres, Apparence / Settings, Appearance"> |

<p align="center"><img src="docs/captures/decembre-13/dock-trois-styles.png" width="760" alt="Le dock en trois styles, sombre et clair / The dock in three styles, dark and light"></p>

## Ruxen aujourd'hui (décembre 2026) · Ruxen today (December 2026)

Voilà où j'en suis. Je ne montre que des captures, le code de ces nouveautés n'est pas publié. Le bureau, Fichiers et les applications ont été capturés sur le vrai système installé sur un disque virtuel x86-64, sans retouche.
> Here's where I'm at. I'm only showing screenshots; the code for these new features isn't published. The desktop, Files and the apps were captured on the real system installed on an x86-64 virtual disk, unedited.

<img src="docs/captures/connexion.png" width="760" alt="Écran de connexion de Ruxen / Ruxen login screen: date, time, avatar and password field over the wallpaper">

**L'Îlot.** Au centre de la barre du haut, il y a maintenant une zone qui change selon ce qui se passe. Fermée, elle affiche l'heure, la musique ou le minuteur en cours. Quand on l'ouvre, on trouve quatre volets :
> **The Island.** In the middle of the top bar there's now an area that changes with what's going on. Closed, it shows the time, the music or the running timer. When you open it, you get four panels:
- **Musique**, pour la lecture et la sortie audio ;
  > **Music**, for playback and audio output;
- **Ma journée**, avec le prochain rendez-vous, un minuteur de concentration et la météo ;
  > **My day**, with the next appointment, a focus timer and the weather;
- **Étagère**, pour garder des fichiers sous la main et les partager ou les envoyer sur un autre appareil ;
  > **Shelf**, to keep files at hand and share them or send them to another device;
- **Actions**, avec les réglages rapides.
  > **Actions**, with the quick settings.

| | |
|---|---|
| <img src="docs/captures/ilot-musique.png" alt="Îlot ouvert sur le volet Musique / Island open on the Music panel"> | <img src="docs/captures/ilot-journee.png" alt="Îlot ouvert sur le volet Ma journée / Island open on the My day panel"> |

**Fichiers, refait de A à Z.** Il s'ouvre sur votre dossier personnel en grandes icônes. En haut, le chemin est cliquable, avec le tri, l'affichage et la recherche. À gauche, les favoris et les emplacements. En bas, le nombre d'éléments et la place libre. Il existe en clair et en sombre, et il se range à moitié d'écran.
> **Files, rebuilt from scratch.** It opens on your home folder with large icons. At the top, a clickable path, with sorting, view options and search. On the left, favorites and locations. At the bottom, the item count and free space. It comes in light and dark, and it snaps to half the screen.

**L'Assistant.** C'est une IA qui tourne sur l'ordinateur : rien ne part sur Internet, et elle ne fait rien sans votre accord. Vous pouvez lui demander de résumer un PDF, d'expliquer une erreur ou de ranger un dossier. Il s'ouvre de n'importe où avec <kbd>Super</kbd>+<kbd>A</kbd>.
> **The Assistant.** It's an AI that runs on the computer: nothing goes out to the Internet, and it does nothing without your consent. You can ask it to summarize a PDF, explain an error or tidy a folder. It opens from anywhere with <kbd>Super</kbd>+<kbd>A</kbd>.

| | |
|---|---|
| <img src="docs/captures/fichiers.png" alt="Nouvelle application Fichiers en mode sombre / New Files app in dark mode"> | <img src="docs/captures/assistant.png" alt="Assistant Ruxen : IA locale / Ruxen Assistant: local AI"> |

**Un bureau qu'on arrange à sa façon.** On peut maintenant vraiment personnaliser le bureau :
> **A desktop you arrange your way.** You can now really customize the desktop:
- poser des **widgets** sur le fond d'écran : calendrier, météo, état du système, tâches, musique en cours, prochains rendez-vous ;
  > put **widgets** on the wallpaper: calendar, weather, system status, tasks, current music, upcoming appointments;
- passer en **mode Personnaliser** pour ajouter, retirer ou déplacer widgets et raccourcis, d'un clic ou en les glissant ;
  > switch to **Customize mode** to add, remove or move widgets and shortcuts, with a click or by dragging them;
- ouvrir les **Réglages rapides** depuis la barre du haut : Wi-Fi, Bluetooth, énergie, mode sombre, luminosité, volume ;
  > open **Quick Settings** from the top bar: Wi-Fi, Bluetooth, power, dark mode, brightness, volume;
- utiliser les nouvelles applications **Météo**, **Calendrier**, **Horloge** et **Calculatrice**, en clair comme en sombre ;
  > use the new **Weather**, **Calendar**, **Clock** and **Calculator** apps, in light or dark;
- régler ses écrans dans des **Paramètres** réorganisés.
  > set up your displays in reorganized **Settings**.

| | |
|---|---|
| <img src="docs/captures/bureau-widgets.png" alt="Bureau avec widgets / Desktop with widgets"> | <img src="docs/captures/personnaliser.png" alt="Mode Personnaliser / Customize mode"> |
| <img src="docs/captures/reglages-rapides.png" alt="Réglages rapides / Quick Settings"> | <img src="docs/captures/parametres-affichage.png" alt="Paramètres, Affichage / Settings, Display"> |
| <img src="docs/captures/meteo.png" alt="Application Météo / Weather app"> | <img src="docs/captures/calendrier.png" alt="Application Calendrier en mode sombre / Calendar app in dark mode"> |
| <img src="docs/captures/horloge.png" alt="Application Horloge / Clock app"> | <img src="docs/captures/calculatrice.png" alt="Application Calculatrice / Calculator app"> |

*Captures prises le 5 décembre 2026 sur le système installé, en machine virtuelle x86-64. Rien n'est inventé : sans connexion ni lieu enregistré, la Météo vous propose simplement d'ajouter un lieu.*
> Screenshots taken on December 5, 2026 on the installed system, in an x86-64 virtual machine. Nothing is made up: with no connection and no saved place, Weather simply offers to add a place.

**Ruxen Studio (en préparation).** Je prépare aussi une suite d'applications pour travailler et créer, en français. Ruxen existera en deux versions : **Ruxen**, le système seul, et **Ruxen Studio**, le système avec la suite.
> **Ruxen Studio (in preparation).** I'm also preparing a suite of apps to work and create. Ruxen will come in two versions: **Ruxen**, the system alone, and **Ruxen Studio**, the system with the suite.

La suite couvrira l'écriture, les tableaux et les présentations, la retouche photo et le dessin, le montage vidéo, le son et la 3D.
> The suite will cover writing, spreadsheets and presentations, photo editing and drawing, video editing, audio and 3D.

La première application, **Écrire**, tourne déjà. Je suis encore en train de la peaufiner, et la capture montre son vrai état, pas une maquette.
> The first app, **Write**, already runs. I'm still polishing it, and the screenshot shows its real state, not a mockup.

<img src="docs/captures/studio-ecrire.png" width="760" alt="Écrire, traitement de texte de Ruxen Studio / Write, the Ruxen Studio word processor">

*Écrire, compilé pour ARM64 et lancé en machine virtuelle. Je suis en train de porter les autres applications.*
> Write, built for ARM64 and running in a virtual machine. I'm porting the other apps.

> Ces captures et l'interface qu'on y voit sont protégées : voir [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md) et [`TRADEMARKS.md`](TRADEMARKS.md).
> > These screenshots and the interface they show are protected: see [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md) and [`TRADEMARKS.md`](TRADEMARKS.md).

## Sur un vrai ordinateur · On a real computer

En décembre 2026, Ruxen OS a démarré jusqu'au bureau sur un vrai PC portable x86-64, avec la session et le dock. Pour ce premier essai, Secure Boot était désactivé. J'ai déjà une version signée qui démarre avec Secure Boot actif en machine virtuelle ; il me reste à l'essayer sur le PC.
> In December 2026, Ruxen OS booted all the way to the desktop on a real x86-64 laptop, with the session and the dock. For this first try, Secure Boot was off. I already have a signed version that boots with Secure Boot on in a virtual machine; I still have to try it on the laptop.

## Ruxen Native, mon propre noyau (en développement) · Ruxen Native, my own kernel (in development)

Ruxen passe sur **Ruxen Native**, un noyau que j'écris de zéro, sans une seule ligne de Linux, pour que Ruxen ne dépende plus de personne. J'ai arrêté la version basée sur Linux, et le code Linux de ce dépôt n'est plus mis à jour.
> Ruxen is moving to **Ruxen Native**, a kernel I'm writing from scratch, without a single line of Linux, so that Ruxen no longer depends on anyone. I've stopped the Linux-based version, and the Linux code in this repository is no longer updated.

- Il a ses propres appels système, écrits en C, en Rust et en assembleur x86-64, et il démarre en UEFI comme en BIOS.
  > It has its own system calls, written in C, Rust and x86-64 assembly, and it boots with UEFI or BIOS.
- Un programme n'a accès qu'à ce qu'on lui donne : un dossier, une adresse réseau, une sortie audio. Il ne peut pas ouvrir n'importe quel fichier ni se connecter n'importe où.
  > A program only gets access to what it's given: a folder, a network address, an audio output. It can't open just any file or connect just anywhere.
- Les applications sont des paquets `.rux` signés. Chacune dit de quoi elle a besoin, et le noyau vérifie la signature avant de la lancer.
  > Apps are signed `.rux` packages. Each one says what it needs, and the kernel checks the signature before running it.
- Dans QEMU, ça marche déjà : plusieurs processeurs, des programmes utilisateur, un système de fichiers qui garde les données, le réseau (DHCP, DNS, TCP), les disques SATA et NVMe, l'USB, les cartes réseau Intel, le son, le clavier en 10 dispositions et un bureau.
  > In QEMU, it already works: multiple processors, user programs, a file system that keeps data, networking (DHCP, DNS, TCP), SATA and NVMe disks, USB, Intel network cards, sound, the keyboard in 10 layouts and a desktop.
- Plus tard, j'aimerais qu'il puisse faire tourner des applications Linux, ce qui me paraît faisable assez vite. Windows et macOS, je regarde encore.
  > Later, I'd like it to run Linux apps, which seems doable fairly soon. Windows and macOS, I'm still looking into it.
- Au démarrage, pas de texte qui défile : on voit tout de suite le logo Ruxen et le reste se fait en arrière-plan. Le journal reste disponible avec `ruxen.verbose` ou sur le port série.
  > At boot, no scrolling text: you see the Ruxen logo right away and the rest happens in the background. The log is still available with `ruxen.verbose` or on the serial port.
- Attention, le noyau et son système tournent encore sur une machine virtuelle et n'ont pas encore été testés sur une vraie machine. Il n'y a pas encore d'accélération graphique ni de Wi-Fi, et le code de Ruxen Native n'est pas publié.
  > Note that the kernel and its system still run in a virtual machine and have not yet been tested on a real computer. There is no graphics acceleration or Wi-Fi yet, and the Ruxen Native code is not published.

| | |
|---|---|
| <img src="docs/captures/noyau-logo.png" alt="Ruxen Native au démarrage / Ruxen Native at boot"> | <img src="docs/captures/noyau-tests.png" alt="Ruxen Native : tests automatiques / Ruxen Native: automated tests"> |
| <img src="docs/captures/decembre-14/noyau-bureau.png" alt="Le bureau Ruxen sur Ruxen Native : fond, barre et dock / The Ruxen desktop on Ruxen Native: wallpaper, bar and dock"> | <img src="docs/captures/decembre-14/noyau-fenetres.png" alt="Fenêtres déplaçables sur Ruxen Native / Movable windows on Ruxen Native"> |

*Le noyau dans QEMU, le 14 décembre 2026. En haut, le démarrage, qui affiche directement le logo, et le journal des tests en mode détaillé (les lignes rouges sont des plantages que je provoque exprès pour vérifier que le noyau les isole). En bas, le bureau Ruxen qui commence à tourner sur mon noyau : le fond, la barre et le dock, et des fenêtres qu'on déplace à la souris. Les polices et le verre ne sont pas encore au niveau de la version Linux.*
> The kernel in QEMU, on December 14, 2026. At the top, the boot, which goes straight to the logo, and the test log in detailed mode (the red lines are crashes I trigger on purpose to check that the kernel isolates them). At the bottom, the Ruxen desktop starting to run on my kernel: the wallpaper, the bar and the dock, and windows you move with the mouse. The fonts and glass aren't up to the Linux version yet.

Plus de détails sur l'état du noyau et ses limites : [`docs/noyau-natif.md`](docs/noyau-natif.md).
> More on the kernel's status and limits: [`docs/noyau-natif.md`](docs/noyau-natif.md).

## Essayer Ruxen · Trying Ruxen

Je construis Ruxen dans Docker et je le teste dans QEMU. Il n'y a pas encore d'image à télécharger. Comme une partie du code n'est pas publiée, les commandes ci-dessous ne suffisent pas à construire Ruxen depuis ce dépôt ; si vous voulez une version complète, écrivez-moi.
> I build Ruxen in Docker and test it in QEMU. There's no image to download yet. Since part of the code isn't published, the commands below aren't enough to build Ruxen from this repository; if you want a complete version, get in touch.

Il vous faut Docker Desktop (ou Docker sous Linux), QEMU avec le firmware UEFI aarch64 (`brew install qemu` sur Mac), Python 3 et environ 40 Go de libre.
> You need Docker Desktop (or Docker on Linux), QEMU with the aarch64 UEFI firmware (`brew install qemu` on Mac), Python 3 and about 40 GB free.

```bash
scripts/build-kernel.sh                 # noyau Linux (long, une seule fois) / Linux kernel (long, once)
scripts/build-desktop.sh                # bureau, applications et paquets .rpk / desktop, apps and .rpk packages
RUXEN_REUSE_PACKAGES=1 scripts/rebuild-all.sh   # image disque + initramfs / disk image + initramfs
RUXEN_GUI=1 scripts/run-qemu-disk.sh    # démarrer dans une fenêtre QEMU / boot in a QEMU window
```

Pour lancer les tests automatiques dans QEMU :
> To run the automated tests in QEMU:

```bash
python3 scripts/test-setup.py           # installateur / installer
python3 scripts/test-desktop.py         # installation complète + bureau / full install + desktop
```

> Attention : ne lancez jamais ces scripts sur un vrai disque. Ils n'écrivent que dans des fichiers image.
> > Careful: never run these scripts on a real disk. They only write to image files.

## Organisation du dépôt · Repository layout

| Dossier / Folder | Contenu / Contents |
|---|---|
| `kernel/` | Configuration du noyau Linux (les sources sont téléchargées à la construction) · *Linux kernel configuration (sources are downloaded at build time)* |
| `native/` | Ruxen Native, mon noyau *(pas encore publié)* · *Ruxen Native, my kernel (not published yet)* |
| `initramfs/` | `init` maison, installation, réseau, paquets, mises à jour · *homemade `init`, installation, networking, packages, updates* |
| `userland/desktop/` | Bureau, Paramètres et applications (C, GTK3) · *Desktop, Settings and apps (C, GTK3)* |
| `userland/setup/` | Installateur graphique (framebuffer) · *Graphical installer (framebuffer)* |
| `userland/browser/` | Navigateur Ruxen (moteur Chromium via Electron) · *Ruxen Browser (Chromium engine via Electron)* |
| `userland/compat/` | Couche isolée pour faire tourner des logiciels Linux existants · *Isolated layer to run existing Linux software* |
| `server/` | Serveur de mises à jour · *Update server* |
| `scripts/` | Construction et tests, un script par étape · *Build and tests, one script per step* |
| `docs/` | Mes notes de conception et mes choix · *My design notes and choices* |

La feuille de route est dans [`PLAN.md`](PLAN.md), et l'architecture dans [`docs/`](docs/).
> The roadmap is in [`PLAN.md`](PLAN.md), and the architecture in [`docs/`](docs/).

## Contribuer · Contributing

Tout le monde peut ouvrir une *issue* pour signaler un bogue, proposer une idée ou donner son avis. Pour le code, je fonctionne pour l'instant sur invitation, après acceptation de l'accord de contribution ([`CLA.md`](CLA.md)). Tout est expliqué dans [`CONTRIBUTING.md`](CONTRIBUTING.md).
> Anyone can open an issue to report a bug, suggest an idea or share feedback. For code, I work by invitation for now, after you accept the contributor agreement ([`CLA.md`](CLA.md)). Everything is explained in [`CONTRIBUTING.md`](CONTRIBUTING.md). Contributions in English are welcome.

## Licence et droits · License and rights

© 2026 Russel (RC Tech). Le résumé est dans [`COPYRIGHT.md`](COPYRIGHT.md).
> © 2026 Russel (RC Tech). The summary is in [`COPYRIGHT.md`](COPYRIGHT.md).

- Le code publié ici est sous GNU General Public License v3.0 ou ultérieure ([`LICENSE`](LICENSE)). Vous pouvez l'utiliser, l'étudier, le modifier et le partager, tant que vos versions modifiées restent sous la même licence et avec leur code source.
  > The code published here is under the GNU General Public License v3.0 or later ([`LICENSE`](LICENSE)). You can use, study, modify and share it, as long as your modified versions stay under the same license, with their source code.
- Le nom « Ruxen », le logo et toute l'identité visuelle (le félin, l'Îlot, les couleurs, les icônes, les fonds d'écran, les sons) m'appartiennent : voir [`TRADEMARKS.md`](TRADEMARKS.md). Si vous faites un dérivé, il doit changer de nom et d'apparence.
  > The name "Ruxen", the logo and the whole visual identity (the feline, the Island, the colors, icons, wallpapers, sounds) belong to me: see [`TRADEMARKS.md`](TRADEMARKS.md). If you make a derivative, it must change its name and look.
- Les captures, maquettes et visuels sont tous droits réservés : voir [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md).
  > Screenshots, mockups and visuals are all rights reserved: see [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md).
- Le noyau Ruxen Native et les nouveautés montrées plus haut ne sont pas publiés et restent ma propriété.
  > The Ruxen Native kernel and the new features shown above aren't published and remain my property.
- Les composants d'autres projets (noyau Linux, GTK…) gardent leurs propres licences : voir [`THIRD_PARTY.md`](THIRD_PARTY.md).
  > Components from other projects (Linux kernel, GTK…) keep their own licenses: see [`THIRD_PARTY.md`](THIRD_PARTY.md).
