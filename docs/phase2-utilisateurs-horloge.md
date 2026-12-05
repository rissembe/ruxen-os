# Phase 2 — utilisateurs et horloge

Le service `30-ntp.svc` lance BusyBox `ntpd` au premier plan (`-n`), supervisé par `init` avec `respawn=yes`. Son serveur par défaut est `pool.ntp.org`. Le service démarre après `10-boot.svc` (DHCP via `rcS`), mais la disponibilité du DNS et du réseau au moment de la première requête reste à vérifier au démarrage.

Les comptes `root` (UID 0) et `ruxen` (UID 1000, groupe 1000) sont déclarés dans `passwd` et `group`. Les deux mots de passe sont verrouillés (`!` dans `shadow`) : aucun secret ni hash fictif n'est fourni. La console série de développement `ttyAMA0` conserve le shell root direct du service `20-console.svc`, sans mot de passe **uniquement par ce chemin**. Ce shell donne un accès administrateur immédiat à toute personne ayant accès à la console série ; il ne convient pas à une machine exposée. Le fichier `/etc/shadow` doit être installé avec le mode `0600` et le propriétaire root ; `build-image.sh` copie actuellement les modes des sources, à contrôler dans l'image finale.

Le répertoire personnel de `ruxen` est `/data/home/ruxen` sur l'ext4 persistant. Il faut encore le créer avec propriétaire `1000:1000` (le script d'image ne crée que `/data/home`). Les fichiers de `/etc`, dont les éventuels changements de comptes ou de DNS, sont volatils avec l'overlay ; seules les données dans `/data` persistent.

À faire : vérifier dans le BusyBox statique réellement copié dans l'image la présence de `ntpd`, `login`, `getty`, `adduser` et `su` avec `busybox --list` ; vérifier aussi la synchronisation NTP après DHCP. Installer et configurer `getty`/`login` avant d'ouvrir une session authentifiée pour `ruxen`, définir une stratégie de mot de passe et de droits administrateur (`sudo` n'est pas fourni ici), puis configurer le fuseau horaire (l'horloge système reste en UTC).

## Mise à jour (test sous QEMU)

- Le BusyBox statique d'Ubuntu 22.04 **n'a pas `ntpd` ni `adduser`** (présents : `login`, `getty`, `su`, `rdate`, `hwclock`). `30-ntp.svc` est donc désactivé (`30-ntp.svc.disabled`) ; l'heure vient pour l'instant de l'horloge matérielle EFI (correcte sous QEMU).
- NTP réel : à faire avec un BusyBox compilé par nos soins (avec `ntpd`) ou chrony / un client NTP maison.
- Vérifié : racine en lecture seule, `/etc` en overlay volatile, `/data` persistant au redémarrage, `/data/home/ruxen` en 1000:1000, prompt `ruxen#` via `/etc/profile` (`sh -l`).
