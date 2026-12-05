<p align="center">
  <img src="userland/desktop/assets/ruxen-logo-256.png" width="128" alt="Logo Ruxen : tête de félin bleu et violet">
</p>

<h1 align="center">Ruxen OS</h1>

<p align="center">
  Un système d'exploitation de bureau libre et complet, construit de zéro <b>autour du noyau Linux</b> :<br>
  son propre démarrage, son propre bureau, ses propres applications.<br>
  <b>Et son propre noyau, Ruxen Native, est en cours de développement</b> pour une version entièrement autonome.
</p>

<p align="center">
  <b>Version 0.3 « Horizon »</b> · en développement actif · aarch64 (x86_64 prévu)
</p>

<p align="center">
  <img src="docs/captures/snap-split.png" width="760" alt="Bureau Ruxen : deux fenêtres côte à côte">
</p>

> **À propos de ce dépôt.** Le code publié ici est **une partie** de Ruxen, mise à jour régulièrement. Plusieurs fonctionnalités restent privées : la suite Ruxen Studio, les widgets du bureau, l'Îlot, l'Assistant, le nouvel explorateur Fichiers, les Réglages rapides, les applications `.rux`, la récupération de fichiers et le Tableau de confiance. **Le dépôt ne se construit donc pas tel quel.** Le travail avance sur des branches séparées, puis rejoint `main`. Pour le code complet (essai, collaboration, question), **contactez-moi** : ouvrez une [*issue*](https://github.com/rissembe/ruxen-os/issues) ou écrivez-moi depuis mon profil GitHub.
>
> *This repository contains part of Ruxen's code, updated regularly. Several features remain private, so it does not build as is. Work happens on branches before reaching `main`. For the full code, please get in touch (open an issue or contact me through my GitHub profile).*

> *English summary:* Ruxen OS is a free, open-source desktop operating system. Today it is built around the Linux kernel, with its own init, installer, package format, update system, desktop shell and native apps. **A from-scratch, independent kernel — Ruxen Native (x86-64, capability-based, written in C and Rust, with its own signed `.rux` application format) — is under active development** and will power a fully standalone version. It already boots under QEMU with SMP, user space, a journaled filesystem, networking, USB, SATA/NVMe and audio drivers. The project is written in French; contributions in English are welcome.

## Pourquoi Ruxen

Ruxen n'est pas une distribution dérivée. Il a son propre :

- **démarrage** : `init` maison, écran de démarrage animé ;
- **installateur** graphique : langue, clavier avec détection, Wi-Fi, fuseau horaire, chiffrement du disque ;
- **format de paquets** `.rpk`, signé, et sa **Boutique** (paquets Ruxen et Flatpak) ;
- **système de mise à jour** A/B avec retour arrière automatique (en cours) ;
- **bureau** : barre d'état, dock, lanceur, fenêtres ancrées à moitié d'écran par glisser, Paramètres complets ;
- **applications natives** : Fichiers, Terminal, Navigateur Ruxen, Courrier, Notes, Calculatrice, Lecteur multimédia, Gestionnaire des tâches, Photos, Documents, Caméra…

Objectifs : rapide, léger (système installé ≈ 2,2 Go) et simple à utiliser, avec des textes clairs plutôt que du jargon.

## Captures

| | |
|---|---|
| <img src="docs/captures/launcher.png" alt="Lanceur"> | <img src="docs/captures/settings-sombre.png" alt="Paramètres en mode sombre"> |
| <img src="docs/captures/terminal.png" alt="Terminal"> | <img src="docs/captures/tasks.png" alt="Gestionnaire des tâches"> |
| <img src="docs/captures/language.png" alt="Installateur"> | |

## Ruxen aujourd'hui (décembre 2026)

Voici où en est Ruxen, **en captures seulement** : le code de ces nouveautés n'est pas publié ici (voir plus haut pour l'obtenir). Les captures du bureau, de Fichiers et des applications viennent du **vrai système installé** sur un disque virtuel x86-64, sans retouche.

<img src="docs/captures/connexion.png" width="760" alt="Écran de connexion de Ruxen : date, heure, avatar et champ du mot de passe sur le fond d'écran">

**L'Îlot.** La barre du haut a maintenant une zone dynamique au centre. Discrète, elle montre l'heure ou ce qui est en cours (musique, minuteur…). Ouverte, elle donne accès à quatre volets :
- **Musique** : lecture, sortie audio ;
- **Ma journée** : prochain rendez-vous, minuteur de concentration, météo ;
- **Étagère** : des fichiers gardés sous la main pour les partager ou les envoyer vers un autre appareil ;
- **Actions** : les réglages rapides.

| | |
|---|---|
| <img src="docs/captures/ilot-musique.png" alt="Îlot ouvert sur le volet Musique : pochette, progression, commandes de lecture et sortie audio"> | <img src="docs/captures/ilot-journee.png" alt="Îlot ouvert sur le volet Ma journée : prochain rendez-vous, minuteur, météo"> |

**Fichiers, entièrement redessiné.** Il s'ouvre sur votre dossier personnel en grandes icônes, avec un chemin cliquable, le tri, l'affichage et la recherche ; à gauche les favoris, les espaces et les emplacements ; en bas le nombre d'éléments et la place disponible. Il existe en clair et en sombre, et se range à moitié d'écran.

**Assistant.** Une IA **locale** : rien ne quitte l'ordinateur, et elle ne lance rien sans votre accord. Vous pouvez lui demander de résumer un PDF, d'expliquer une erreur ou de ranger un dossier. Elle s'ouvre partout avec <kbd>Super</kbd>+<kbd>A</kbd>.

| | |
|---|---|
| <img src="docs/captures/fichiers.png" alt="Nouvelle application Fichiers en mode sombre : dossier personnel en grandes icônes, barre latérale et place disponible"> | <img src="docs/captures/assistant.png" alt="Assistant Ruxen : IA locale, zone de demande et suggestions"> |

**Un bureau à votre main.** Le bureau se personnalise maintenant en profondeur :
- **widgets** posés sur le fond d'écran : calendrier, météo, état du système, tâches, lecture en cours, rendez-vous à venir ;
- **mode Personnaliser** : on ajoute, retire et déplace widgets et raccourcis d'un clic ou par glisser-déposer ;
- **Réglages rapides** depuis la barre du haut : Wi-Fi, Bluetooth, énergie, mode sombre, luminosité, volume ;
- de nouvelles applications : **Météo**, **Calendrier**, **Horloge**, **Calculatrice**, en clair et en sombre ;
- des **Paramètres** réorganisés, avec la gestion des écrans.

| | |
|---|---|
| <img src="docs/captures/bureau-widgets.png" alt="Bureau avec widgets : calendrier, météo, état du système, tâches, lecture en cours et rendez-vous à venir"> | <img src="docs/captures/personnaliser.png" alt="Mode Personnaliser : choix des widgets du bureau et des raccourcis à glisser"> |
| <img src="docs/captures/reglages-rapides.png" alt="Réglages rapides ouverts depuis la barre du haut : Wi-Fi, Bluetooth, énergie, mode sombre, luminosité et volume"> | <img src="docs/captures/parametres-affichage.png" alt="Paramètres, rubrique Affichage : disposition des écrans, résolution, fréquence et échelle"> |
| <img src="docs/captures/meteo.png" alt="Application Météo : invite à ajouter un lieu, prévisions sur la semaine et par heure"> | <img src="docs/captures/calendrier.png" alt="Application Calendrier en mode sombre : vue du mois, rendez-vous et notes de la journée"> |
| <img src="docs/captures/horloge.png" alt="Application Horloge en mode sombre : heure locale et horloges mondiales"> | <img src="docs/captures/calculatrice.png" alt="Application Calculatrice en mode sombre : modes standard, scientifique, programmeur et convertisseur"> |

*Captures réelles du système installé (5 décembre 2026), en machine virtuelle x86-64. Aucune donnée inventée : sans connexion ni lieu enregistré, la météo invite simplement à ajouter un lieu.*

**Ruxen Studio (en préparation).** Une suite d'applications de bureautique et de création, natives et en français, qui sera proposée en deux éditions :
- **Ruxen** : le système seul ;
- **Ruxen Studio** : le système avec la suite.

Elle comprend :
- **bureautique** : écrire, calculer, présenter ;
- **image** : retouche, dessin ;
- **vidéo** : montage, effets ;
- **son** : studio ;
- **3D** : plans, volumes…

La première application de la suite, **Écrire**, tourne déjà. Elle est encore en finition : la capture ci-dessous montre l'état réel, pas la maquette.

<img src="docs/captures/studio-ecrire.png" width="760" alt="Écrire, l'application de traitement de texte de Ruxen Studio, ouverte sur un document">

*Capture réelle d'Écrire, compilée pour ARM64 et lancée en machine virtuelle. Les autres applications de la suite sont en cours de portage.*

> Ces captures et l'interface qu'elles montrent sont protégées : voir [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md) et [`TRADEMARKS.md`](TRADEMARKS.md).

## Sur du vrai matériel

Ruxen OS a démarré **jusqu'au bureau sur un vrai PC portable x86-64** (décembre 2026), avec sa session et son dock. Ce premier essai s'est fait avec Secure Boot désactivé. Une version signée démarre déjà avec Secure Boot actif en machine virtuelle ; elle reste à essayer sur le PC.

## Ruxen Native : le noyau maison (en développement)

Ruxen OS est aujourd'hui construit **autour du noyau Linux**, et c'est la version utilisable. En parallèle, je développe **Ruxen Native**, un noyau écrit de zéro (aucune ligne de Linux), pour offrir à terme une version de Ruxen **entièrement autonome**.

- **Indépendant** : sa propre interface d'appels système, en C, Rust et assembleur x86-64 ; démarrage UEFI ou BIOS.
- **Sûr par conception** : un programme ne reçoit que ce qu'on lui donne (*capabilities*) : un dossier, un hôte réseau, une sortie audio. Pas de `open(chemin)` ni de `socket()` ouverts à tous.
- **Applications `.rux`** : un conteneur **signé (Ed25519)** dont le manifeste liste les autorités demandées ; il est vérifié avant toute exécution.
- **Déjà fonctionnel dans QEMU** : multiprocesseur, programmes en espace utilisateur, système de fichiers journalisé persistant, réseau complet (DHCP, DNS, TCP), pilotes SATA, NVMe, USB, cartes Intel, audio, clavier à 10 dispositions, bureau en espace utilisateur.
- **Compatibilité prévue** : des « personnalités » pour exécuter des applications Linux (réaliste à court terme), puis Windows et macOS (à l'étude).
- **Démarrage soigné** : au démarrage, aucun texte : on voit directement le logo Ruxen et tout se passe en arrière-plan, comme sur macOS ou Windows (le journal reste disponible avec `ruxen.verbose` ou sur le port série).
- **Honnêteté** : pas encore testé sur du matériel réel, pas d'accélération graphique, pas de Wi-Fi. Le code de Ruxen Native n'est pas publié.

| | | |
|---|---|---|
| <img src="docs/captures/noyau-logo.png" alt="Ruxen Native au démarrage : directement le logo Ruxen et une barre de progression, aucun texte"> | <img src="docs/captures/noyau-tests.png" alt="Ruxen Native : tests automatiques, les erreurs en rouge sont des pannes de programmes provoquées volontairement et isolées par le noyau"> | <img src="docs/captures/noyau-bureau.png" alt="Bureau de Ruxen Native : deux applications en espace utilisateur, fenêtres déplaçables à la souris"> |

*Captures du noyau dans QEMU : le démarrage (directement le logo, tout se passe en arrière-plan, sans défilement de texte à la Linux), le journal des tests automatiques en mode verbeux (les lignes rouges sont des pannes de programmes provoquées exprès, que le noyau isole), et le bureau avec deux applications en espace utilisateur.*

Détails, état et limites : [`docs/noyau-natif.md`](docs/noyau-natif.md).

## Essayer Ruxen

Ruxen se construit dans Docker (environnement Linux) et se teste dans QEMU. Il n'y a pas encore d'image téléchargeable. Comme certaines parties ne sont pas publiées, les commandes ci-dessous **ne suffisent pas** à construire Ruxen à partir de ce dépôt ; pour une version complète, contactez-moi.

**Prérequis** : Docker Desktop (ou Docker sous Linux), QEMU avec le firmware UEFI aarch64 (`brew install qemu` sur Mac), Python 3, environ 40 Go libres.

```bash
scripts/build-kernel.sh                 # noyau Linux (long, une seule fois)
scripts/build-desktop.sh                # bureau, applications et paquets .rpk
RUXEN_REUSE_PACKAGES=1 scripts/rebuild-all.sh   # image disque + initramfs
RUXEN_GUI=1 scripts/run-qemu-disk.sh    # démarrer dans une fenêtre QEMU
```

Tests automatiques dans QEMU :

```bash
python3 scripts/test-setup.py           # installateur
python3 scripts/test-desktop.py         # installation complète + bureau
```

> **Attention** : ne lancez aucun script sur un vrai disque. Les scripts n'écrivent que dans des fichiers image.

## Organisation du dépôt

| Dossier | Contenu |
|---|---|
| `kernel/` | Configuration du noyau Linux (les sources sont téléchargées à la construction) |
| `native/` | Ruxen Native, le noyau maison *(non publié pour l'instant)* |
| `initramfs/` | `init` maison, installation, réseau, paquets, mises à jour |
| `userland/desktop/` | Bureau, Paramètres et applications natives (C, GTK3) |
| `userland/setup/` | Installateur graphique (framebuffer) |
| `userland/browser/` | Navigateur Ruxen (moteur Chromium via Electron) |
| `userland/compat/` | Couche de compatibilité isolée pour les logiciels Linux existants |
| `server/` | Serveur de mises à jour |
| `scripts/` | Construction et tests, un script par étape |
| `docs/` | Conception, décisions et notes de travail |

Feuille de route : [`PLAN.md`](PLAN.md). Architecture et choix : [`docs/`](docs/).

## Contribuer

Les *issues* (bogues, idées, retours) sont ouvertes à tous. Les contributions de code se font pour l'instant **sur invitation**, après acceptation de l'accord de contribution ([`CLA.md`](CLA.md)). Lisez [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Licence et droits

© 2026 Russel (RC Tech). Résumé dans [`COPYRIGHT.md`](COPYRIGHT.md).

- **Code publié dans ce dépôt** : GNU General Public License v3.0 ou ultérieure ([`LICENSE`](LICENSE)). Vous pouvez l'utiliser, l'étudier, le modifier et le redistribuer, à condition que les versions modifiées restent sous la même licence, avec leur code source.
- **Nom, logo et identité visuelle** (« Ruxen », le félin, l'Îlot, la palette, les icônes, les fonds d'écran, les sons) : réservés, voir [`TRADEMARKS.md`](TRADEMARKS.md). Un dérivé doit changer de nom et d'apparence.
- **Captures, maquettes et visuels** : tous droits réservés, voir [`LICENCE-VISUELS.md`](LICENCE-VISUELS.md).
- **Non publiés** : le noyau Ruxen Native et les nouveautés présentées ci-dessus restent la propriété exclusive de leur auteur.
- **Composants tiers** (noyau Linux, GTK…) : leurs propres licences, voir [`THIRD_PARTY.md`](THIRD_PARTY.md).
