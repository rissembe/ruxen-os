# Connexion à Ruxen OS

Définir les mots de passe avant de construire l'image. `RUXEN_PASSWORD` configure le compte `ruxen` et `RUXEN_ROOT_PASSWORD` configure `root` ; leurs valeurs sont hachées pendant le build.

```sh
export RUXEN_PASSWORD='mot-de-passe-ruxen'
export RUXEN_ROOT_PASSWORD='mot-de-passe-root'
scripts/rebuild-all.sh
```

Avec ces variables, la console série demande un identifiant et un mot de passe. Si aucun mot de passe n'est fourni au build, elle démarre en **mode dev**, directement dans un shell root, sans authentification. Ne pas utiliser cette image sur un système exposé.

Les changements faits avec `passwd` pendant l'exécution ne persistent pas après redémarrage : `/etc` est un overlay volatile. Il faut reconstruire l'image avec les nouveaux mots de passe. `su` ne dispose pas du bit setuid dans cette image BusyBox ; un utilisateur ordinaire ne peut donc pas s'en servir pour devenir root.

Le test automatisé `scripts/test-boot.sh` utilise le mode dev par défaut. Pour une image avec connexion, fournir `RUXEN_TEST_ROOT_PASSWORD` (le mot de passe root utilisé au build), ou conserver `RUXEN_ROOT_PASSWORD` dans l'environnement. Le test se connecte en root, vérifie l'UID 0 puis demande l'arrêt. Un mot de passe du seul compte `ruxen` ne suffit pas pour ce test d'arrêt administrateur.

Le test force la console série et le mode snapshot QEMU : ses écritures sont temporaires et ne modifient pas `images/os.img`. Le lanceur manuel accepte aussi `RUXEN_SNAPSHOT=1` et un chemin de firmware personnalisé via `RUXEN_FIRMWARE`.
