# Composants tiers

Ruxen OS s'appuie sur des logiciels libres. Chacun garde sa propre licence : la licence du code de Ruxen (GPL-3.0-or-later, [`LICENSE`](LICENSE)) ne s'applique pas à eux. Les images construites contiennent l'inventaire complet de ces composants, avec leurs textes de licence (`/usr/share/doc/*/copyright`, et `packages.tsv` produit à la construction).

## Inclus dans ce dépôt

| Composant | Emplacement | Licence |
|---|---|---|
| Glyphes rastérisés de la police Lato | `userland/setup/ruxen-font.h` | SIL Open Font License 1.1 |
| Clé publique de signature Flathub | `userland/desktop/assets/flathub.gpg` | Donnée publique (Flathub) |
| Configuration du noyau Linux | `kernel/config-aarch64-v6.12.99` | GPL-2.0 (comme le noyau) |

## Téléchargés à la construction (non inclus dans le dépôt)

| Composant | Rôle | Licence |
|---|---|---|
| Noyau Linux 6.12 | Noyau du système | GPL-2.0-only avec exception des appels système |
| Bibliothèques Debian bookworm (GTK3, Mesa, GStreamer, Xorg, glibc…) | Bibliothèques provisoires, remplacées peu à peu par la Forge Ruxen ([`docs/base-ruxen.md`](docs/base-ruxen.md)) | Licences propres à chaque paquet (GPL, LGPL, MIT, BSD…) |
| Electron 45 (Chromium) | Moteur du Navigateur Ruxen | MIT, BSD-3-Clause et licences Chromium |
| `@ghostery/adblocker*` | Bloqueur de publicités du navigateur | MPL-2.0 |
| `electron-chrome-extensions`, `electron-chrome-web-store` | Extensions Chrome dans le navigateur | MIT |
| Police Manrope | Titres de l'interface | SIL Open Font License 1.1 |
| Police JetBrains Mono | Terminal et code | SIL Open Font License 1.1 |
| LibreOffice, VLC | Applications incluses dans l'image | MPL-2.0 / GPL-2.0+ |

## Obligations pour les images distribuées

Quand Ruxen distribuera des images, il fournira, pour les composants GPL et LGPL, le code source correspondant ou une offre écrite d'y accéder, avec nos éventuelles modifications (configuration du noyau incluse). Voir [`docs/licences-et-identite.md`](docs/licences-et-identite.md).
