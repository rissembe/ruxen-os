# Splash Ruxen

Compilation sur Linux aarch64 :

```sh
gcc -static -O2 -o ruxen-splash userland/splash/ruxen-splash.c -lm
```

Installer le binaire dans `/bin/ruxen-splash` de l'image système. Le service `05-splash.svc` le lance au démarrage. Il s'arrête après 6,5 s en laissant la dernière image ; il sort proprement si `/dev/fb0` est absent.

Test sans framebuffer : `./ruxen-splash --ppm /tmp/ruxen.ppm --at 4000 --size 1280x800`.

Options : `--fb CHEMIN`, `--hold` (attente de SIGTERM/SIGINT), `--no-cursor`, `--ppm FICHIER`, `--at MS`, `--size LxH`. `--size` concerne le PPM.

Le rendu RGB et le logo sont partagés avec le setup dans `userland/gfx/ruxen-gfx.h`. Le build doit conserver ce chemin relatif.

Performance : le fond radial est calculé une seule fois puis recopié. Après la première image, seule la zone centrale animée est convertie et copiée par lignes dans le framebuffer, à 30 images/s au maximum. Au-delà de 1080 pixels sur la plus petite dimension, le rendu framebuffer est fait à demi-résolution puis agrandi par duplication de pixels. Le PPM conserve sa résolution demandée. Mesure CPU sans framebuffer : `./ruxen-splash --bench 30` (quatre résolutions de 800×600 à 4K).

Diagnostic UTM : si `init` écrit `/run/ruxen-no-accel`, une bannière ambre apparaît en bas du splash. `--force-warning` la prévisualise avec `--ppm` ; sans ce marqueur ni cette option, le PPM normal reste inchangé.
