# Installateur framebuffer Ruxen OS

Refonte du 1er décembre 2026 : **codé, non compilé**. Les validations QEMU du
20 novembre concernaient la version précédente. Cette refonte doit être compilée
et testée. Aucun nouvel environnement graphique ni paquet requis par
le programme : C99, libc, libm, framebuffer et evdev.

## Parcours et commandes

Bienvenue/langue → clavier → réseau facultatif → fuseau → disque → compte →
résumé avec confirmation explicite → installation réelle → redémarrage.

- Langues : français, anglais, espagnol, allemand, portugais, italien,
  néerlandais, arabe. Les textes de l'assistant restent français.
- Quatorze dispositions, cinq lignes par page. Flèches ou boutons pour parcourir.
  Tab ou clic active le champ de test ; Tab en sort. F2 ou « Détecter » demande
  les touches A puis Z et propose AZERTY, QWERTY, QWERTZ ou Bépo. La détection
  n'identifie pas toutes les variantes régionales : vérifier dans le champ.
- La saisie evdev utilise `ruxen-keyboard.h` : normal, Maj gauche/droite, AltGr,
  accents directs et effacement UTF-8. Les touches mortes ne sont pas composées.
  Les dispositions internationales ont des accents directs sur AltGr. L'arabe
  est configurable, mais la police bitmap ne couvre pas son alphabet ni le RTL.
- Wi-Fi : `wifi-list` TSV et `wifi-connect`, secret sur stdin. Recherche et état
  réseau dans des processus enfants, sans bloquer le dessin. Jusqu'à 32 réseaux,
  six par page. Réseau absent ou sans Wi-Fi : étape sautée. F10 ou « Passer »
  fonctionne pendant la recherche et la saisie. Échap retourne à l'état réseau.
- Fuseaux : dix-huit villes/régions, six par page, horloge locale renouvelée.
- Disque : live exclu, aucune destination par défaut ; pages de quatre disques,
  actualisation automatique ou F5/R. La jauge ESP/racine/données reprend le plan
  du backend. Le résumé impose une case explicite (Espace ou clic) puis Installer.
- Compte : nom complet, identifiant dérivé et modifiable, machine, mot de passe
  et confirmation, robustesse, connexion automatique, initiales et quatre couleurs.
  Tab parcourt les champs puis les options. Entrée depuis les initiales avance.
- Échap/Retour revient aux étapes précédentes ; pendant l'écriture du disque,
  la navigation est désactivée. Le succès propose le redémarrage ordonné par init.

Le compte est préparé dans `/data/home/<identifiant>`. Le profil utilise
`~/.config/ruxen/desktop.ini` et un `avatar.png` compatible avec le login existant.
Le mode `--avatar CHEMIN COULEUR TEXTE` produit ce PNG en C sans framebuffer,
convertisseur ni bibliothèque de compression : DEFLATE stocké, CRC et Adler-32.
Le fichier RGB 256×256 pèse environ 193 Kio par compte.

## Vérifications et aperçu

Sans compiler ni lancer le backend destructif :

```sh
cc -fsyntax-only -Wall -Wextra -Werror -std=c99 userland/setup/ruxen-setup.c
python3 userland/setup/test-settings.py
sh -n initramfs/etc/ruxen-install
sh -n initramfs/etc/ruxen-autoinstall
sh -n initramfs/etc/start-setup
```

Sur macOS, la première commande ne vérifie **pas** la branche `__linux__`.
Le test Python exerce les vrais blocs shell de validation/persistance dans un
répertoire temporaire, sans montage, disque ni hachage de secret.

Vérification : `scripts/check-c.sh userland/setup/ruxen-setup.c`, puis build Linux et
`python3 scripts/test-setup.py [--install]`, `scripts/test-install.sh`.

Après compilation seulement, le binaire Linux accepte :

```sh
ruxen-setup --ppm ecran.ppm --size 1280x800 --preview 0
```

Indices : 0 langue, 1 clavier, 9 réseau, 10 fuseau, 2 disque, 3 compte, 4 résumé,
6 progression, 7 succès, 8 erreur. L'ancien écran 5 est conservé comme alias de
navigation vers le résumé. `--screen` reste compatible avec `--preview`.
`--keys` rejoue les caractères et `\n`, `\t`, `\u`, `\d`, `\b`, `\e`.
Le mode aperçu ne peut pas lancer une installation ni demander un redémarrage.
`--bench N`, `--no-keyboard` et `--force-warning` restent disponibles.

La console série conserve son shell. Root peut utiliser le FIFO de développement
`/run/ruxen-setup-input` (0600), avec les flèches ANSI et les caractères ASCII :

```sh
stty -echo -icanon; cat > /run/ruxen-setup-input; stty sane
```

Ne pas y envoyer de secrets. Le clavier USB/tablette/souris reste le chemin
normal. Les mesures de rendu ne journalisent ni les touches ni les valeurs du compte.

## A/B et chiffrement

Le parcours ajoute Chiffrement entre Compte et Résumé : option désactivée par
défaut, phrase indépendante (12 caractères minimum), confirmation et robustesse.
Tab parcourt option/phrase/confirmation ; Espace active l’option. Une différence
entre les deux phrases empêche de continuer. Le secret passe uniquement sur stdin.

Indices supplémentaires d’aperçu : 11 chiffrement, 12 déverrouillage, 13 mise à
jour au démarrage. `--unlock PARTITION FICHIER_CLAVIER` est réservé à init ;
`--update-boot` réutilise le moteur graphique du splash et le fichier de
progression existant. Les trois essais de déverrouillage s’effectuent dans un
processus fils, sans bloquer le dessin. Le mode aperçu ne lance pas cryptsetup.

Le frontend d’aperçu **a été compilé sur macOS** avec C11, `-Wall -Wextra -Werror`.
La nouvelle branche Linux, l’installation A/B et le déverrouillage réel restent
**codés, non vérifiés**. Le format disque historique décrit plus haut est remplacé
par ESP 512 Mio + deux systèmes de 6 Gio minimum + données ; prévoir 20 Gio pour
les tests.
