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

---

## 🇬🇧 English version

# Third-party components

Ruxen OS relies on free software. Each component keeps its own license: Ruxen's code license (GPL-3.0-or-later, [`LICENSE`](LICENSE)) does not apply to them. Built images contain the full inventory of these components, with their license texts (`/usr/share/doc/*/copyright`, and `packages.tsv` produced at build time).

## Included in this repository

| Component | Location | License |
|---|---|---|
| Rasterized glyphs of the Lato font | `userland/setup/ruxen-font.h` | SIL Open Font License 1.1 |
| Flathub public signing key | `userland/desktop/assets/flathub.gpg` | Public data (Flathub) |
| Linux kernel configuration | `kernel/config-aarch64-v6.12.99` | GPL-2.0 (like the kernel) |

## Downloaded at build time (not in the repository)

| Component | Role | License |
|---|---|---|
| Linux kernel 6.12 | System kernel | GPL-2.0-only with syscall exception |
| Debian bookworm libraries (GTK3, Mesa, GStreamer, Xorg, glibc…) | Temporary libraries, gradually replaced by the Ruxen Forge ([`docs/base-ruxen.md`](docs/base-ruxen.md)) | Each package's own license (GPL, LGPL, MIT, BSD…) |
| Electron 45 (Chromium) | Ruxen Browser engine | MIT, BSD-3-Clause and Chromium licenses |
| `@ghostery/adblocker*` | Browser ad blocker | MPL-2.0 |
| `electron-chrome-extensions`, `electron-chrome-web-store` | Chrome extensions in the browser | MIT |
| Manrope font | Interface titles | SIL Open Font License 1.1 |
| JetBrains Mono font | Terminal and code | SIL Open Font License 1.1 |
| LibreOffice, VLC | Apps included in the image | MPL-2.0 / GPL-2.0+ |

## Obligations for distributed images

When Ruxen distributes images, it will provide, for GPL and LGPL components, the corresponding source code or a written offer to access it, with any changes we made (kernel configuration included). See [`docs/licences-et-identite.md`](docs/licences-et-identite.md).
