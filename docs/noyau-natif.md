# Ruxen Native — le noyau maison de Ruxen OS

> **État : en développement, pas encore publié.** Ruxen OS fonctionne aujourd'hui sur le noyau Linux (c'est la version utilisable). Ruxen Native est un second noyau, écrit de zéro, qui donnera à terme une version de Ruxen **entièrement autonome**. Son code sera publié ici lorsqu'il sera prêt et testé.

## Pourquoi un noyau de plus ?

Linux est un excellent noyau, mais il porte l'héritage de plusieurs décennies : une interface d'appels système ouverte à tout (un programme peut tenter d'ouvrir n'importe quel chemin, n'importe quelle adresse réseau), des millions de lignes, une licence et une gouvernance qui ne sont pas les nôtres. Ruxen Native part d'une autre idée : **un programme ne reçoit que ce qu'on lui donne explicitement**.

C'est aussi un projet pour comprendre et construire un système propre, lisible, que son auteur peut tenir en tête.

## Ce que c'est

- Un noyau **indépendant** : aucune ligne de Linux ni d'un autre noyau, sa **propre interface d'appels système** (40 appels spécifiés).
- Écrit en **C**, avec de l'assembleur x86-64 et du **Rust** (gestion des objets mémoire), sans bibliothèque externe.
- **x86-64, démarrage UEFI ou BIOS** (chargeur Limine). Testé dans QEMU.
- Un système de **capabilities** : pas de `open(chemin)` global, pas de `socket()` ambiant. Une application détient des jetons (un répertoire, un hôte réseau, une sortie audio) et ne peut rien d'autre.
- Un format d'applications **`.rux`** : un conteneur **signé (Ed25519)** dont le manifeste liste les autorités demandées, vérifié avant toute exécution.

## Un démarrage sans texte

Pas de défilement de lignes de journal : au démarrage, l'écran affiche directement le **logo Ruxen** avec une barre de progression discrète, pendant que le système s'initialise en arrière-plan. Le journal du noyau part sur le port série ; il s'affiche à l'écran seulement avec l'option `ruxen.verbose`, ou en cas de panne grave.

## Ce qui fonctionne aujourd'hui (sous QEMU)

| Domaine | État |
|---|---|
| Mémoire, interruptions, multiprocesseur (SMP) | ✔ gestion physique et virtuelle, ordonnanceur préemptif sur plusieurs cœurs |
| Programmes en espace utilisateur | ✔ ring 3, ELF, W^X, SMEP/SMAP/UMIP, état FPU/SSE/AVX par tâche |
| Fichiers | ✔ VFS, système de fichiers journalisé **rxfs** (persistant, résiste aux coupures simulées) |
| Réseau | ✔ Ethernet, ARP, IPv4, ICMP, UDP, DHCP, DNS, TCP ; cartes virtio et Intel e1000/e1000e |
| Stockage | ✔ virtio, SATA (AHCI), NVMe |
| Périphériques | ✔ USB (xHCI, clavier et souris), clavier PS/2, 10 dispositions de clavier, audio Intel HD Audio |
| Affichage | ✔ moteur 2D, gestionnaire de fenêtres et applications en ring 3 |
| Alimentation | ✔ tables ACPI/SMBIOS, arrêt, redémarrage, horloge, bouton d'alimentation |
| Applications | ✔ lanceur `.rux` signé, avec capabilities réseau, fichiers, audio |

## Ce qui n'est pas fait

- **Aucun test sur du matériel réel** : tout est validé dans QEMU. Les pilotes réels (SATA, NVMe, USB, cartes réseau) n'ont pas encore rencontré de vrais circuits.
- Pas encore : carte graphique accélérée, Wi-Fi, Bluetooth, veille, sécurité complète du réseau (pas de TLS dans le noyau), applications utilisables au quotidien.
- Le noyau ne se préempte pas lui-même (seuls les programmes utilisateur sont interrompus).

## Compatibilité avec les logiciels existants (conception)

Pour faire tourner des applications venues d'ailleurs, Ruxen Native prévoit des **personnalités** : de petits programmes en espace utilisateur qui traduisent les appels d'un autre système en capabilities Ruxen.

- **Linux** (exécutables ELF) : la première cible, réaliste à court terme.
- **Windows** (exécutables PE) et **macOS** : plus lointains ; conception seulement, rien n'est codé.

Chaque application étrangère n'aurait que les capabilities déclarées dans son manifeste `.rux` ; elle ne verrait jamais le reste du système.

## Comment ça avance

Le développement avance par vagues : un chantier (mémoire, réseau, stockage, USB, audio…), des tests automatiques sous QEMU, puis une intégration. Chaque fonction annoncée ci-dessus est couverte par un test qui tourne dans un émulateur.

La version Linux de Ruxen reste la référence utilisable ; le noyau maison la rejoindra quand il pourra démarrer le bureau complet et les applications sur du matériel réel.
