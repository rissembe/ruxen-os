#!/usr/bin/env python3
"""Logo du Navigateur Ruxen : détoure le fond blanc et décline les tailles.

Usage : gen-browser-logo.py <logo-source.png> <dossier-sortie>
Écrit logo-{512,256,128,64,48,32}.png (carrés, fond transparent).
Exécuté dans Docker (python3-pil), étape « navigateur » du Dockerfile du bureau.
"""
import sys
from pathlib import Path
from PIL import Image

SIZES = (512, 256, 128, 64, 48, 32)


def white_to_alpha(img):
    """« Couleur vers alpha » (blanc) : garde l'aspect sur fond blanc,
    rend le fond et les franges antialiasées transparents."""
    img = img.convert('RGBA')
    px = img.load()
    w, h = img.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            alpha = max(255 - r, 255 - g, 255 - b) / 255.0
            if alpha <= 0.02:
                px[x, y] = (0, 0, 0, 0)
                continue
            # Couleur d'origine avant mélange avec le blanc.
            def un(c):
                return max(0, min(255, round((c - 255 * (1 - alpha)) / alpha)))
            px[x, y] = (un(r), un(g), un(b), round(alpha * a))
    return img


def main():
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    img = white_to_alpha(Image.open(src))
    box = img.getchannel('A').point(lambda v: 255 if v > 8 else 0).getbbox()
    img = img.crop(box)
    side = max(img.size)
    margin = round(side * 0.04)
    square = Image.new('RGBA', (side + 2 * margin, side + 2 * margin), (0, 0, 0, 0))
    square.paste(img, ((square.width - img.width) // 2, (square.height - img.height) // 2), img)
    for s in SIZES:
        square.resize((s, s), Image.LANCZOS).save(out / f'logo-{s}.png', optimize=True)
    print('logos :', ', '.join(str(s) for s in SIZES))


if __name__ == '__main__':
    main()
