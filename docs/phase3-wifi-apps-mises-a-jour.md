# Phase 3 — Wi-Fi, applications et mises à jour

La maquette simule ces choix ; le système réel doit encore les implémenter.

- **Wi-Fi** : activer `cfg80211`, `mac80211` et les pilotes des cartes ciblées ; inclure le firmware nécessaire depuis `linux-firmware`. Choisir `wpa_supplicant` ou `iwd`, ajouter `rfkill`, intégrer le service à notre init à services et au DHCP existant. Prévoir détection des réseaux, stockage des secrets et mode hors ligne.
- **Mises à jour** : choisir un gestionnaire de paquets et un dépôt signé ; raccorder les mises à jour système au mécanisme A/B du plan, avec retour arrière. Définir le canal de publication Ruxen.
- **Applications préinstallées** : Firefox, VLC, LibreOffice réduit à Writer/Calc/Impress, un gestionnaire de fichiers et un lecteur PDF. Calculatrice, terminal, paramètres, éditeur de texte simple et visionneuse d’images sont des outils légers écrits par Ruxen. Tous doivent fonctionner hors ligne. GIMP, Thunderbird, Inkscape, Audacity, Flatpak/Boutique et pilotes propriétaires restent des extras téléchargeables. La pile Wayland, Mesa, libc et l’accélération GPU doivent être adaptées à ces applications.

## Budget de taille

**Ordres de grandeur estimés, non mesurés.** Les dépendances partagées ne doivent être comptées qu’une fois. Objectif : image installée autour de **4 Go**, plafond absolu **5 à 6 Go**. La racine actuelle de 512 Mo est trop petite ; la maquette montre une partition système de 8 Go pour laisser de la place à l’image et à son évolution, sans confondre taille de partition et taille de l’image.

| Poste | Estimation non mesurée |
| --- | ---: |
| Noyau et modules | 200 Mo |
| Userland de base, libc et services | 350 Mo |
| Wayland, Mesa et polices | 750 Mo |
| Firmware élagué | 200 Mo |
| Firefox et dépendances propres | 450 Mo |
| LibreOffice Writer/Calc/Impress réduit | 1 100 Mo |
| VLC, gestionnaire de fichiers, lecteur PDF | 500 Mo |
| Applications maison | 30 Mo |
| **Total cible estimé** | **3 580 Mo ≈ 4 Go** |
| **Marge sous 6 Go** | **≈ 2 420 Mo** |

Pistes de légèreté et de vitesse : racine `squashfs` compressée en zstd et en lecture seule, cohérente avec l’architecture actuelle racine RO + `/data` ; modules noyau et firmwares élagués par matériel cible ; polices limitées ; démarrage parallèle des services ; éviter `journald` et `dbus` lorsqu’aucune fonction retenue ne les exige. Mesurer le temps de démarrage et la taille sur les machines cibles, puis ajuster la connexion entre services Ruxen et noyau.

## Décisions pour Russel

1. Quelles cartes Wi-Fi et architectures cibler en premier ? `wpa_supplicant` ou `iwd` ? Où conserver les identifiants ?
2. Quel gestionnaire de paquets, dépôt signé et canal de mises à jour ?
3. Quelle taille de partition racine et quelle répartition A/B, sous le plafond d’image installée de 5 à 6 Go ?
4. Quelle compression `squashfs`/zstd et quel arbitrage taille contre vitesse de démarrage ?
5. Une édition minimale distincte de l’édition complète préinstallée est-elle souhaitée ?
