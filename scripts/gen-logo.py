#!/usr/bin/env python3
"""Génère toutes les variantes du logo Ruxen (félin) depuis l'image source.

Source : userland/desktop/assets/logo-felin-source.png (logo sur fond blanc).
S'exécute dans Docker (Pillow, NumPy, potrace) : scripts/gen-logo.sh.

Sorties :
  userland/desktop/assets/ruxen-logo.png          512 px, fond transparent (fonds clairs)
  userland/desktop/assets/ruxen-logo-sombre.png   512 px, liseré lumineux (fonds sombres)
  userland/desktop/assets/ruxen-logo-symbolic.svg silhouette vectorielle d'une couleur (barre, 16 px)
  userland/desktop/assets/ruxen-logo-256.png      pour le README
  userland/gfx/ruxen-logo-rgba.h                  160 px RGBA prémultiplié (splash, installateur)
"""
import subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(sys.argv[1] if len(sys.argv) > 1 else '.')
A = ROOT / 'userland/desktop/assets'
src = np.asarray(Image.open(A / 'logo-felin-source.png').convert('RGBA')).astype(np.float64) / 255

# 1. Fond blanc → transparence exacte : on retrouve l'alpha et la couleur d'origine
#    en inversant le mélange sur blanc (c_affiché = a·c + (1−a)·1).
rgb, alpha_in = src[..., :3], src[..., 3]
a = np.clip(1 - rgb.min(axis=2), 0, 1)
a = np.where(a < 0.02, 0, a)                     # bruit du fond
with np.errstate(divide='ignore', invalid='ignore'):
    color = np.where(a[..., None] > 0, (rgb - (1 - a[..., None])) / a[..., None], 0)
color = np.clip(color, 0, 1)
a = a * alpha_in
img = Image.fromarray((np.dstack([color, a]) * 255).round().astype(np.uint8), 'RGBA')

# 2. Recadrage serré puis carré avec une petite marge.
img = img.crop(img.getbbox())
side = int(max(img.size) * 1.08)
square = Image.new('RGBA', (side, side), (0, 0, 0, 0))
square.paste(img, ((side - img.width) // 2, (side - img.height) // 2), img)
master = square.resize((1024, 1024), Image.LANCZOS)

def save(im, name, size):
    im.resize((size, size), Image.LANCZOS).save(A / name, optimize=True)

save(master, 'ruxen-logo.png', 512)
save(master, 'ruxen-logo-256.png', 256)

# 3. Variante pour fonds sombres : liseré bleu clair diffus derrière le félin.
al = master.getchannel('A')
halo_a = al.filter(ImageFilter.MaxFilter(15)).filter(ImageFilter.GaussianBlur(10))
halo = Image.new('RGBA', master.size, (150, 185, 255, 0))
halo.putalpha(halo_a.point(lambda v: int(v * .55)))
dark = Image.alpha_composite(halo, master)
save(dark, 'ruxen-logo-sombre.png', 512)

# 4. Silhouette vectorielle d'une couleur (potrace) : forme pleine, l'œil évidé.
mask = np.asarray(master.getchannel('A').resize((768, 768), Image.LANCZOS)) > 110
lum = np.asarray(master.convert('L').resize((768, 768), Image.LANCZOS))
eye = (lum > 190) & mask                          # l'œil lumineux devient un trou
shape = mask & ~eye
Image.fromarray(np.where(shape, 0, 255).astype(np.uint8)).save('/tmp/shape.pbm')
subprocess.run(['potrace', '/tmp/shape.pbm', '-s', '-o', '/tmp/shape.svg', '--turdsize', '20',
                '--alphamax', '1.1', '--opttolerance', '0.3', '--color', '#2e3440'], check=True)
svg = Path('/tmp/shape.svg').read_text()
# Icône « symbolique » GTK : une seule couleur, recolorée par le thème.
svg = svg.replace('fill="#2e3440"', 'fill="#bebebe"')
(A / 'ruxen-logo-symbolic.svg').write_text(svg)

# 5. Pour le splash et l'installateur (framebuffer, sans décodeur PNG).
n = 160
# Le splash est sur fond sombre : variante au liseré lumineux.
small = np.asarray(dark.resize((n, n), Image.LANCZOS)).astype(np.uint32)
pm = small.copy()
for c in range(3):
    pm[..., c] = (small[..., c] * small[..., 3] + 127) // 255
words = [f'0x{int(p[3]):02x}{int(p[0]):02x}{int(p[1]):02x}{int(p[2]):02x}' for p in pm.reshape(-1, 4)]
lines = [', '.join(words[i:i + 12]) for i in range(0, len(words), 12)]
(ROOT / 'userland/gfx/ruxen-logo-rgba.h').write_text(
    '/* Logo Ruxen (félin) 160×160, ARGB 32 bits prémultiplié. Généré par scripts/gen-logo.py. */\n'
    '#ifndef RUXEN_LOGO_RGBA_H\n#define RUXEN_LOGO_RGBA_H\n#include <stdint.h>\n'
    f'enum {{ RUXEN_LOGO_W = {n}, RUXEN_LOGO_H = {n} }};\n'
    'static const uint32_t ruxen_logo_argb[RUXEN_LOGO_W * RUXEN_LOGO_H] = {\n  '
    + ',\n  '.join(lines) + '\n};\n#endif\n')
print('logo : variantes générées')
