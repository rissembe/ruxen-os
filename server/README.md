# Serveur de mises à jour Ruxen

Développement local uniquement. Python 3 standard, pas de dépendance pip.
Les clés privées restent hors de `www` et hors du dépôt.

## Construire une version (Linux)

On prépare une racine minimale complète (init recompilé, BusyBox, outils,
configuration et version dans os-release). Construire d’abord l’initramfs de
cette même version, puis :

```sh
export RUXEN_UPDATE_BASE=/chemin/racine-minimale
export RUXEN_SIGNING_KEY=/chemin/prive/build.pem
export RUXEN_UPDATE_URL=http://10.0.2.2:8765
export RUXEN_UPDATE_TITLE='Ruxen — L’esprit tranquille'
export RUXEN_UPDATE_HIGHLIGHTS=/chemin/notes-commerciales.txt
scripts/build-update.sh
```

Les notes sont trois à six phrases UTF-8 courtes (une par ligne), destinées aux
utilisateurs. Exemple : « Vos fichiers restent à leur place. » Une nouvelle
version doit avoir un nouveau VERSION_ID dans la base. Le script refuse de
remplacer une image existante. Les paquets système sont lus dans
`build/desktop/packages`. Le noyau et l’initramfs proviennent de `images/`.
La sortie est `build/update/ruxen-<version>.img`, `.img.sig`, `latest.json`, `.sig`.
Les URL HTTP d’exemple sont réservées au test QEMU explicitement activé.

## Publier localement

```sh
server/publish.sh stable
python3 server/serve.py --port 8765
```

Le serveur écoute sur 127.0.0.1. QEMU rejoint le Mac par 10.0.2.2 ; ne pas
exposer le serveur sur toutes les interfaces sans raison. Les listes de dossiers
sont désactivées, les liens extérieurs refusés, les réponses non mises en cache.
Les requêtes `Range: bytes=N-` permettent la reprise avec curl.

`publish.sh` vérifie les signatures, copie l’image et sa signature sous `images/`,
régénère le manifeste et les notes HTML puis signe les nouveaux octets. Les
objets de version sont immuables. Manifeste et signature sont renommés en dernier ;
une requête au milieu de ces deux renommages peut échouer à la vérification,
sans installer de contenu non authentifié : il suffit de rechercher à nouveau.

Option : définir `RUXEN_PUBLISH_PACKAGES=/chemin/archives-rpk` pour publier les
paquets optionnels vérifiés dans `www/packages`, avec un index signé. Les trois
paquets système restent exclusivement dans l’image A/B. Leur ancien protocole
reste disponible via `/etc/ruxen-pkg check-updates|update`. Pour ces paquets,
`/etc/ruxen/channel` doit viser `https://hote/packages` (HTTPS obligatoire).

Le client système lit :

```text
channel=http://10.0.2.2:8765
branch=stable
```

Ce fichier est `/etc/ruxen/update.conf`. Créer `/data/system/update-dev` seulement
sur la cible virtuelle de test. L’exception HTTP autorise uniquement cette
passerelle et un port explicite, sans redirection. En production : HTTPS avec
certificat valide, sans le marqueur de développement.

## Préparation Cloudflare R2, sans transfert

```sh
python3 server/r2-plan.py --bucket NOM_CHOISI > /tmp/ruxen-r2-plan.json
```

L’inventaire contient chaque clé d’objet, son chemin local, sa taille et son ordre
de publication pour un futur adaptateur de la CLI **cf**. Il ne contient aucun
secret et n’effectue aucune requête réseau. Russel doit choisir le compte, le
bucket, le domaine HTTPS et la CLI cf exacte avant de raccorder son verbe
d’envoi : aucune syntaxe d’upload non vérifiée n’est exécutée.

Publier d’abord images, signatures, paquets et notes (phase 1), puis index et
manifestes signés (phase 2). Rendre seulement les objets publics en lecture,
jamais les clés de signature. Désactiver le cache des manifestes ou imposer leur
revalidation ; les objets de version peuvent être mis en cache durablement.
La signature protège le contenu indépendamment de l’hébergement.

## Tests

`python3 scripts/test-update.py --self-test` travaille uniquement dans un dossier
temporaire : publication signée système et RPK, métadonnées et refus d’altération,
blocs GRUB, Range simulé en mémoire et plan disque. Le réseau réel n’est pas
exercé dans le bac à sable (bind interdit). La recette complète se lance dans
QEMU, voir `python3 scripts/test-update.py --help`.
