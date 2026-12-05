# Cartes Ruxen 0.3

Cartes est un programme natif GTK3. Il dessine les tuiles dans Cairo et ne lance pas un navigateur pour afficher une carte. Le lien d’attribution ouvre seulement la page de licence.

## Utilisation

- Déplacer la carte en la faisant glisser ; zoomer avec la molette, un double-clic, un pincement ou les boutons. Le nord reste en haut.
- Valider une adresse dans la recherche ; aucune requête n’est envoyée pendant la frappe. Choisir un résultat pour afficher son adresse et ses coordonnées.
- Saisir `48.85,2.35` ou `geo:48.85,2.35` pour aller à des coordonnées. La barre du bas affiche celles du pointeur, en décimal et en degrés, minutes et secondes.
- Cliquer un point pour le sélectionner, puis « Copier / partager le lien geo: » ou « Enregistrer ce lieu ». Le lien copié se partage dans une autre application.
- Sélectionner un point et « Départ », puis un autre point et « Itinéraire ». Le départ initial est le centre de la dernière vue. Choisir voiture, vélo ou marche.
- « Mesurer » demande deux clics et donne une distance à vol d’oiseau.
- « PNG » et « Imprimer » reprennent la vue et son attribution, sans télécharger de zone supplémentaire.

« Ma position » utilise uniquement le service système GeoClue2, après contrôle de Confidentialité. En son absence, saisir des coordonnées dans la recherche. Cartes n’appelle aucun service de localisation IP directement. Les fournisseurs de GeoClue doivent être configurés par le système pour respecter les choix de confidentialité de l’utilisateur.

## Services et données

Préférences permet de changer les serveurs sans recompilation. Les champs initiaux viennent du manifeste du bundle. Seul HTTPS est pris en charge. La recherche doit accepter l’API Nominatim ; les itinéraires doivent accepter OSRM avec `geometries=geojson&steps=true`. Le profil d’un serveur détermine réellement le mode de déplacement : vélo et marche sont volontairement sans serveur initial pour ne pas afficher un itinéraire automobile sous un autre nom.

Le serveur OSRM de démonstration a un usage limité. Pour une diffusion à grande échelle, fournir des services adaptés et vérifier leurs conditions d’utilisation. Les noms de rues viennent du serveur ; les consignes principales sont traduites en français, sans prétendre fournir une navigation vocale complète.

- Cache : `~/.cache/ruxen/cartes/`, plafond de 256 Mio ; purge à dépassement et au premier travail réseau. Les en-têtes `Cache-Control`/`Expires` déterminent l’expiration, avec sept jours par défaut. Les tuiles expirées sont revalidées avec `If-Modified-Since` ; deux travailleurs maximum, uniquement les tuiles visibles, aucune zone hors ligne préchargée. Les tuiles en erreur restent neutres pour éviter une boucle de requêtes ; relancer l’application pour réessayer.
- Favoris : `~/.local/share/ruxen/cartes/favoris.json`.
- Dernière vue et serveurs : `~/.local/share/ruxen/cartes/preferences.ini`.
- Recherche : uniquement sur validation, au plus une demande par seconde par instance. Pour un déploiement multi-utilisateur, prévoir un service Nominatim propre et une limitation globale adaptée.

Politiques consultées : [tuiles OSM](https://operations.osmfoundation.org/policies/tiles/) et [Nominatim](https://operations.osmfoundation.org/policies/nominatim/).

## Construction et vérification

Sous Linux, avec GCC, Python 3, OpenSSL, pkg-config et les bibliothèques de développement GTK3, libcurl (7.85 minimum), json-glib :

```sh
RUXEN_SIGNING_KEY=/chemin/prive/construction.pem userland/maps/build.sh /tmp/cartes-sortie
build/maps/ruxen-maps --test-json
cc -std=c11 -Wall -Wextra userland/maps/test-geo.c -lm -o /tmp/test-geo
/tmp/test-geo
PYTHONDONTWRITEBYTECODE=1 python3 userland/maps/test-paquet.py
```

La clé est obligatoire et reste hors du dépôt. La sortie ne doit pas déjà contenir `Cartes.rxapp`. Le script produit le bundle, le `.desktop`, le `.rpk` et sa signature détachée `.rpk.sig` compatible avec `ruxen-pkg`. Le paquet installe sous `/usr/lib/ruxen/apps/`, sans télécharger de dépendances.

## Contrat de signature et intégration

`SIGNATURE` est une signature binaire OpenSSL SHA-256/RSA de l’inventaire UTF-8 : une ligne `sha256` + deux espaces + chemin POSIX relatif + saut de ligne, triée par chemin. Inclure tous les fichiers, sauf le fichier racine `SIGNATURE`. Refuser tout lien symbolique et tout nom comportant un saut de ligne. L’inventaire est recalculé au contrôle, pas fourni par l’application.

Avant tout lancement, y compris via `.desktop`, le lanceur de confiance doit reconstruire cet inventaire puis exécuter, sans shell :

```sh
openssl dgst -sha256 -verify /etc/ruxen/keys/packages.pem -signature Cartes.rxapp/SIGNATURE /tmp/inventaire-recalcule
```

Le chemin de la clé publique est à adapter à la clé de construction déjà utilisée par Ruxen. Le répertoire contenant l’application et ses parents ne doivent pas être modifiables pendant le contrôle et le lancement. Un échec bloque l’exécution. Le `.desktop` généré pointe directement vers le binaire pour compatibilité ; il ne fournit donc pas, seul, cette vérification. Il faut le raccorder au lanceur de confiance avant diffusion.

Le lanceur et le dock parcourent `/usr/lib/ruxen/apps/*.rxapp/manifest` puis `/data/apps/*.rxapp/manifest`, vérifient `format=rxapp-1` et exposent nom, icône, catégories et autorisations. Fichiers présente le dossier comme une application unique et lance son `exec` après vérification ; `%u` est remplacé par un argument URI, sans interprétation shell. `geo:` est associé à `org.ruxen.Cartes.desktop`. Le paquet fourni cible l’installation système ; une installation Boutique doit adapter les chemins du `.desktop` à `/data/apps` et refaire la signature du paquet si son contenu change.
