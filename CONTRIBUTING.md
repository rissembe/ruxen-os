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

---

## 🇬🇧 English version

# Contributing to Ruxen OS

Thank you for your interest! Every kind of help counts: code, testing, design, translations, documentation, user feedback.

## Contributions by invitation

For now, **code contributions are by invitation**. To take part:

1. open an "I want to contribute" issue describing what interests you and what you can do;
2. if your profile matches a need, you will be invited to the project;
3. before your first contribution, you accept the contributor agreement [`CLA.md`](CLA.md).

Unsolicited pull requests may be closed without review. Issues (bugs, ideas, feedback) remain open to everyone.

The public repository only contains part of Ruxen: the Ruxen Native kernel and the features in development are not published (see [`COPYRIGHT.md`](COPYRIGHT.md)).

## Before you start

- Read the [`README.md`](README.md), then [`PLAN.md`](PLAN.md) to see what is in progress.
- For a large change, open an issue first to discuss it.
- The project is written in **French** (code, comments, interface, documentation). Issues and pull requests in English are welcome.

## Principles

1. **Ruxen is a system of its own.** It must not become a derived distribution: no native `apt`/`dpkg`, no other distribution's name in the interface. Ruxen tools (init, `.rpk`, `ruxen-pkg`, `ruxen-admin`…) come first.
2. **Light and fast.** State how much weight your change adds to the image. No blocking command on the GTK interface thread.
3. **Plain wording.** The interface speaks to everyone: "Encrypt the disk", not "LUKS2". Technical details go into a "Details" panel.
4. **Security.** No password, private key or token in the repository. Administrator actions go through `ruxen-admin` with fixed verbs and validated arguments; no `system()` with user data.
5. **Never write to a real disk** in scripts: image files only.

## Code style

- C: `-Wall -Wextra` with no new warning, GTK3, asynchronous (`GSubprocess`, `g_child_watch_add`).
- Shell: POSIX `sh` for what runs inside Ruxen, `bash` for build scripts.
- One script per step in `scripts/`.
- Visual style: ink `#14161f`, surfaces `#fbfaf7`, amber accent `#e39b2d`, 12 px corners, Manrope and JetBrains Mono fonts.

## Proposing a change

1. Once invited, fork the repository and create a branch (`fix/…`, `feature/…`).
2. Check that it compiles: `scripts/check-c.sh userland/desktop/your-file.c`.
3. If possible, test in QEMU (`python3 scripts/test-desktop.py`) and attach screenshots for any visible change.
4. Open a pull request explaining **what**, **why** and **how it was checked**.

## License of contributions

Every contribution implies accepting the contributor agreement [`CLA.md`](CLA.md): you remain the author, but you grant the project maintainer the right to publish your contribution under the repository's GPL-3.0-or-later **or under another license** (for example for the unpublished parts of Ruxen). Also add a `Signed-off-by: Your Name <address>` line to your commits (`git commit -s`), following the [Developer Certificate of Origin](https://developercertificate.org/).

Contributions grant no rights to the Ruxen name, logo or visual identity ([`TRADEMARKS.md`](TRADEMARKS.md)).

## Reporting a problem

Open an issue with: what you did, what you expected, what happened, and the log if possible (Settings > System > Diagnostics). For a security flaw, see [`SECURITY.md`](SECURITY.md): do not publish it in an issue.
