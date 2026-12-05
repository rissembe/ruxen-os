# Base Ruxen : sortir progressivement de Debian

Règle de Russel (1er décembre 2026) : Ruxen est un système à part entière, pas une Debian rhabillée. Debian peut dépanner, mais Ruxen doit avoir ses propres composants.

## Où on en est

**Déjà à Ruxen** (écrit pour Ruxen, aucun équivalent Debian) :
- démarrage : `init` maison, splash, installateur graphique ;
- paquets : format `.rpk` signé, `ruxen-pkg`, Ruxen Update (en cours) ;
- administration : `ruxen-admin`, réseau `ruxen-network`, disques `ruxen-disk` (en cours) ;
- bureau : barre, dock, lanceur, fenêtres ancrées, Paramètres, connexion, verrouillage ;
- applications : Fichiers, Terminal, Notes, Boutique, Courrier, Calculatrice, Lecteur, Gestionnaire des tâches, Navigateur Ruxen, Photos, Vidéo, Documents, Caméra (en cours) ;
- noyau Linux compilé par Ruxen, avec sa propre configuration.

**Encore pris chez Debian** : 766 paquets binaires bookworm, utilisés comme **réserve de bibliothèques** (GTK, Mesa, GStreamer, Xorg, glibc, polices, LibreOffice…). Ils ne sont pas visibles comme Debian :
- pas d'`apt`/`dpkg` natifs : la commande `apt` du terminal passe par `ruxen-compat`, une couche isolée ;
- `os-release`, `issue`, `motd`, `bash.bashrc` et `~/.bashrc` sont ceux de Ruxen ;
- la configuration propre aux outils Debian (debconf, ucf, motd dynamique…) est retirée de l'image.

## Étape suivante : la Forge Ruxen

Construire nous-mêmes, depuis les sources officielles, les composants que l'on prend aujourd'hui chez Debian :
- **Recettes** dans `forge/<composant>.recette` : source, version, empreinte SHA-256, options de compilation, fichiers à garder.
- **Construction** dans Docker (`scripts/forge.sh <composant>`). L'environnement de compilation peut rester Debian : il n'est jamais livré.
- **Sortie** : paquets `.rpk` Ruxen.

Ce qu'on y gagne :
- **Taille** : on ne compile que ce qui sert (pilotes, langues, documentation).
- **Vitesse** : optimisation pour les processeurs ciblés.
- **Maîtrise** : chaque bibliothèque a une version et une configuration choisies par Ruxen.

Ordre proposé, du plus rentable au plus long :
1. **Mesa** (pilote expérimental) : garder seulement les pilotes utiles (virtio-gpu pour les machines virtuelles, Panfrost, V3D, Freedreno, logiciel). Sans LLVM, on enlève environ 130 Mo (`libLLVM` 106 Mo, `libz3` 21 Mo).
2. Polices, icônes, thèmes, données (fuseaux, langues) : simple et très visible.
3. Pile graphique : cairo, pango, harfbuzz, freetype, fontconfig, gdk-pixbuf, GTK3.
4. Son et vidéo : GStreamer et ses greffons choisis.
5. Serveur graphique : Xorg ou, à terme, un compositeur Wayland Ruxen.
6. Socle : glibc, zlib, OpenSSL, bash, coreutils. Option : remplacer certains outils par des versions Ruxen.

Chaque composant passe le test QEMU complet avant de remplacer la version Debian. Les deux coexistent pendant la transition.

## Licences

« Propriétaire » est possible pour **le code écrit par Ruxen** (bureau, applications, installateur, outils), sous la licence de ton choix. En revanche, les composants libres gardent leurs règles :
- noyau Linux et bash : GPL ;
- GTK, glibc et Mesa : LGPL ou MIT.

Il faut publier leurs sources (ou un lien vers ces sources), avec nos modifications éventuelles. Les applications maison qui les utilisent restent à nous. Voir `docs/licences-et-identite.md`.
