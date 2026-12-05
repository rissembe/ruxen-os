# Contribuer à Ruxen OS

Merci de votre intérêt ! Toute aide compte : code, tests, design, traductions, documentation, retours d'utilisation.

## Contributions sur invitation

Pour l'instant, **les contributions de code se font sur invitation**. Pour participer :

1. ouvrez une *issue* « Je veux contribuer » en présentant ce qui vous intéresse et ce que vous savez faire ;
2. si votre profil correspond à un besoin, vous serez invité sur le projet ;
3. avant votre première contribution, vous acceptez l'accord de contribution [`CLA.md`](CLA.md).

Les *pull requests* non sollicitées peuvent être fermées sans examen. Les *issues* (bogues, idées, retours) restent ouvertes à tous.

Le dépôt public ne contient qu'une partie de Ruxen : le noyau Ruxen Native et les nouveautés en développement ne sont pas publiés (voir [`COPYRIGHT.md`](COPYRIGHT.md)).

## Avant de commencer

- Lisez le [`README.md`](README.md), puis [`PLAN.md`](PLAN.md) pour savoir ce qui est en cours.
- Pour une grosse modification, ouvrez d'abord une *issue* pour en discuter.
- Le projet est rédigé en **français** (code, commentaires, interface, documentation). Les *issues* et *pull requests* en anglais sont acceptées.

## Principes

1. **Ruxen est un système à part entière.** On ne le transforme pas en distribution dérivée : pas d'`apt`/`dpkg` natifs, pas de nom d'une autre distribution dans l'interface. Les outils Ruxen (init, `.rpk`, `ruxen-pkg`, `ruxen-admin`…) sont préférés.
2. **Léger et rapide.** Indiquez le poids ajouté à l'image par votre modification. Aucune commande bloquante dans le fil de l'interface GTK.
3. **Textes simples.** L'interface parle à tout le monde : « Chiffrer le disque », pas « LUKS2 ». Les détails techniques vont dans un volet « Détails ».
4. **Sécurité.** Aucun mot de passe, clé privée ni jeton dans le dépôt. Les actions administrateur passent par `ruxen-admin` avec des verbes fixes et des arguments validés ; pas de `system()` avec des données de l'utilisateur.
5. **Jamais d'écriture sur un vrai disque** dans les scripts : uniquement des fichiers image.

## Style du code

- C : `-Wall -Wextra` sans nouvel avertissement, GTK3, asynchrone (`GSubprocess`, `g_child_watch_add`).
- Shell : POSIX `sh` pour ce qui tourne dans Ruxen, `bash` pour les scripts de construction.
- Un script par étape dans `scripts/`.
- Style visuel : encre `#14161f`, surfaces `#fbfaf7`, accent ambre `#e39b2d`, coins 12 px, polices Manrope et JetBrains Mono.

## Proposer une modification

1. Une fois invité, *forkez* le dépôt et créez une branche (`correctif/…`, `fonction/…`).
2. Vérifiez la compilation : `scripts/check-c.sh userland/desktop/votre-fichier.c`.
3. Si possible, testez dans QEMU (`python3 scripts/test-desktop.py`) et joignez des captures pour toute modification visible.
4. Ouvrez une *pull request* qui explique **quoi**, **pourquoi** et **comment c'est vérifié**.

## Licence des contributions

Toute contribution suppose l'acceptation de l'accord de contribution [`CLA.md`](CLA.md) : vous restez auteur, mais vous accordez au responsable du projet le droit de publier votre contribution sous la GPL-3.0-or-later du dépôt **ou sous une autre licence** (par exemple pour les parties non publiées de Ruxen). Ajoutez aussi une ligne `Signed-off-by: Votre Nom <adresse>` à vos commits (`git commit -s`), selon le [Developer Certificate of Origin](https://developercertificate.org/).

Les contributions ne donnent aucun droit sur le nom, le logo ni l'identité visuelle de Ruxen ([`TRADEMARKS.md`](TRADEMARKS.md)).

## Signaler un problème

Ouvrez une *issue* avec : ce que vous avez fait, ce que vous attendiez, ce qui s'est passé, et le journal si possible (Paramètres > Système > Diagnostic). Pour une faille de sécurité, voyez [`SECURITY.md`](SECURITY.md) : ne la publiez pas dans une *issue*.
