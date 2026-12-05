# Format des applications Ruxen : `.rxapp` et `.rpk`

Décision de Russel (1er décembre 2026) : chaque logiciel officiel de Ruxen porte l'extension de Ruxen, comme les applications du Mac sont des `.app` livrées dans des `.dmg`. Les logiciels officiels sont de vrais programmes natifs, pas des pages ouvertes dans le navigateur.

## L'application : `<Nom>.rxapp` (un dossier)

```
Cartes.rxapp/
  manifest          id, nom, version, description, catégories, types de fichiers, autorisations
  bin/ruxen-maps    le programme (natif, GTK3)
  share/icon.svg    l'icône (et icon-<taille>.png si besoin)
  share/…           données propres à l'application (traductions, styles)
  lib/              bibliothèques propres à l'application, si nécessaire
  SIGNATURE         signature SHA-256 de l'empreinte de tous les fichiers (clé de construction Ruxen)
```

`manifest` (texte `clé=valeur`, UTF-8) :

```
format=rxapp-1
id=org.ruxen.Cartes
name=Cartes
version=0.3.0
exec=bin/ruxen-maps %u
icon=share/icon.svg
description=Plans, recherche d'adresses et itinéraires
categories=Utility;Maps;
mime=x-scheme-handler/geo;
permissions=network;location
```

Emplacements :
- applications du système : `/usr/lib/ruxen/apps/<Nom>.rxapp` (dans l'image en lecture seule, mises à jour par Ruxen Update) ;
- applications installées depuis la Boutique : `/data/apps/<Nom>.rxapp`.

Le lanceur, le dock et Fichiers lisent les manifestes de ces deux dossiers (un fichier `.desktop` est aussi généré pour la compatibilité). Dans Fichiers, un dossier `.rxapp` s'affiche comme **une seule application** avec son icône ; un double-clic la lance.

`permissions` alimente la page Confidentialité (caméra, micro, localisation, réseau, fichiers).

## Le fichier d'installation : `<Nom>.rpk`

Archive signée existante (`manifest` + `root/`), contenant `root/usr/lib/ruxen/apps/<Nom>.rxapp/` (ou `root/<Nom>.rxapp/` pour la Boutique). Double-clic sur un `.rpk` → la Boutique ouvre une fiche « Installer Cartes ? » (nom, éditeur, taille, autorisations demandées), vérifie la signature, installe.

Type de fichier : `application/x-ruxen-package` (`*.rpk`) et `inode/x-ruxen-app` (dossiers `*.rxapp`).

## Migration

Cartes est la première application au format `.rxapp`. Les autres applications officielles (Photos, Documents, Caméra, Montage, Disques, Calculatrice, Courrier, Gestionnaire des tâches…) suivront une à une, sans changer leur code : seul leur emballage change.
