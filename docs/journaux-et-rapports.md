# Journaux, rapports de plantage et remontée vers l'équipe

## Ce qui existe déjà (vérifié sous QEMU, 20 nov. 2026)

Tout est écrit dans `/data/log/` (partition persistante) ; si `/data` est absent, dans `/run/` (volatil).

| Fichier | Contenu | Écrit par |
|---|---|---|
| `install.log` | journal d'installation : version du noyau, disposition du disque, mode de console (login ou développement) | `scripts/build-image.sh` (futur installateur) |
| `boot.log` | une ligne par démarrage : date, noyau, architecture | init (`initramfs/init.c`) |
| `crash.log` | service tué par un signal (SIGSEGV, SIGKILL…), avec la date et le PID | init |
| `errors.log` | service terminé avec un code d'erreur, ou abandonné après des redémarrages trop rapides | init |
| `messages` | journal système : messages des services et du noyau (`klogd` → `syslogd`) | services `15-syslog` et `16-klogd` |

Rotation : `messages` passe en `messages.1` au démarrage s'il dépasse 1 Mo (le BusyBox d'Ubuntu n'a pas les options de rotation de `syslogd`).
Aucun mot de passe ni contenu de fichier n'est écrit dans ces journaux.

## Ce qui reste à faire

1. **Plantage du noyau (panic)** : activer `pstore`/`ramoops` pour garder les derniers messages après un redémarrage brutal, et les copier dans `/data/log/` au boot suivant.
2. **Plantages d'applications** : récupérer les `core dumps` de façon limitée (taille plafonnée) ou, mieux, une trace résumée (programme, signal, pile) pour ne pas gonfler le disque.
3. **Envoi vers l'équipe** : un petit service qui, **seulement si l'utilisateur a accepté et qu'il est en ligne**, envoie les nouveaux rapports en HTTPS. Il lui faut :
   - un point de réception (par exemple un Cloudflare Worker + stockage) à décider ;
   - une file d'attente locale (`/data/log/outbox/`) pour envoyer plus tard hors ligne ;
   - un identifiant d'installation aléatoire, jamais lié à la personne.
4. **Paramètres Ruxen** : un interrupteur pour activer/désactiver l'envoi, et un bouton « voir ce qui sera envoyé ».

## Règles de confidentialité (à respecter)

- **Opt-in** : l'envoi est **désactivé par défaut** ; l'installateur le demande clairement (écran « Aider à améliorer Ruxen »), et l'utilisateur peut changer d'avis à tout moment.
- **Contenu limité** : version de Ruxen, matériel, messages d'erreur du noyau et des services, journal d'installation. **Jamais** : mots de passe, fichiers personnels, contenu de `/data`, historique de navigation.
- **Transparence** : l'utilisateur peut lire un rapport avant l'envoi.
- **Durée de conservation** et droit de suppression à définir côté serveur (la distribution est destinée à des utilisateurs, notamment en Europe : RGPD).
- Pas d'envoi tant que le consentement n'est pas donné, même en mode développement.

## Décisions à prendre par Russel

- Où recevoir les rapports (serveur, stockage, qui y a accès, combien de temps on les garde) ?
- Un identifiant d'installation anonyme est-il acceptable, ou aucun identifiant ?
- Faut-il un journal « développement » plus bavard, activable seulement par les développeurs ?
