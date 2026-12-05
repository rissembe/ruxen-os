# Paquets Ruxen, format RPK v1

Ruxen possède un format et un gestionnaire de paquets propres. APT, dpkg et les dépôts Debian ne sont pas le gestionnaire du système installé. Aucun dépôt Ruxen public n'est encore déployé : le mode hors ligne est réel et l'interface signale l'absence de canal de mise à jour au lieu de simuler un téléchargement.

## Format

Un fichier `.rpk` est une archive tar gzip avec `manifest` et `root/`. Le manifeste contient `format=rpk-1`, nom, version, architecture, taille installée et description. Une signature RSA/SHA-256 séparée `.rpk.sig` porte sur l'intégralité de l'archive. Le gestionnaire `/etc/ruxen-pkg` vérifie la signature et la structure avant d'extraire. Les manifestes installés sont conservés sous `/usr/share/ruxen/installed` et recopiés dans les données persistantes.

Trois paquets pour le prototype :
- `ruxen-runtime` : bibliothèques, pile graphique, polices et outils communs.
- `ruxen-applications` : navigateur, bureautique, multimédia et PDF.
- `ruxen-desktop` : programmes Ruxen compilés depuis ce dépôt, configuration et visuels.

`build/signing/development.pem` est une clé privée locale de développement, non versionnée et jamais copiée dans l'image. Seule la clé publique est embarquée dans `/etc/ruxen/keys/build.pem`. Une clé et une procédure de signature de production restent à préparer avant publication.

## Provenance et indépendance

Le noyau et l'init sont ceux du projet. Le bureau, le login, les outils graphiques Ruxen et le gestionnaire RPK sont développés ici. Le prototype utilise encore des binaires et bibliothèques tiers préparés depuis les archives Debian ARM64 comme moyen d'amorçage. L'inventaire de provenance est `build/desktop/packages.tsv`, embarqué comme `components.tsv`. Ce n'est pas une distribution déjà entièrement reconstruite depuis les sources amont : cette étape reste nécessaire pour supprimer cette dépendance de préparation. Changer le format des archives ne suffit pas à affirmer une indépendance complète de toute provenance Debian.

Les outils de build emploient Docker/Debian ou Ubuntu sur le Mac ; ces environnements de compilation ne sont pas l'init ni le gestionnaire de paquets de Ruxen. Les notices de licence des composants tiers sont conservées ; leur code GPL et les sources correspondantes devront être fournis selon leurs licences lors d'une distribution publique.

## Canal de mises à jour

`/etc/ruxen/channel` peut contenir une URL HTTPS contrôlée par Ruxen. Le gestionnaire récupère `index` et `index.sig`, vérifie l'index avec la clé du projet, puis les signatures des paquets. Une entrée est `nom|version|sha256|URL-HTTPS-du-paquet`. Sans canal, aucune prétendue mise à jour n'est effectuée. Le système installé est en lecture seule : la mise à jour atomique A/B et la gestion du retour arrière restent à implémenter.

Commandes : `scripts/build-desktop.sh`, `scripts/test-packages.sh`, puis `scripts/rebuild-all.sh`. Pour itérer sur l'init ou le frontend sans recompresser les paquets inchangés : `RUXEN_REUSE_PACKAGES=1 scripts/rebuild-all.sh`.
