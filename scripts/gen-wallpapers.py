#!/usr/bin/env python3
"""Génère les fonds d'écran vectoriels de Ruxen (SVG, quelques Ko chacun).

Usage : python3 scripts/gen-wallpapers.py  → userland/desktop/assets/wallpapers/*.svg
Formes déterministes (graine fixe) : la sortie est reproductible.
"""
import math, random
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / 'userland/desktop/assets/wallpapers'
W, H = 2560, 1600


def svg(name, defs, body):
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / f'{name}.svg').write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" '
        f'preserveAspectRatio="xMidYMid slice"><defs>{defs}</defs>{body}</svg>\n')


def lin(i, stops, x2=0, y2=1):
    s = ''.join(f'<stop offset="{o}" stop-color="{c}"/>' for o, c in stops)
    return f'<linearGradient id="{i}" x1="0" y1="0" x2="{x2}" y2="{y2}">{s}</linearGradient>'


def rad(i, stops, cx=.5, cy=.5, r=.5):
    s = ''.join(f'<stop offset="{o}" stop-color="{c}" stop-opacity="{a}"/>' for o, c, a in stops)
    return f'<radialGradient id="{i}" cx="{cx}" cy="{cy}" r="{r}">{s}</radialGradient>'


def ridge(rng, base, amp, rough, step=40):
    """Ligne de crête : somme de sinusoïdes + bruit, fermée vers le bas."""
    ph = [rng.uniform(0, 6.28) for _ in range(4)]
    pts = []
    for x in range(0, W + step, step):
        y = base
        for k, (f, a) in enumerate([(1.3, 1), (2.9, .5), (6.1, .22), (13.0, .1)]):
            y -= amp * a * math.sin(x / W * f * math.pi + ph[k])
        y += rng.uniform(-rough, rough)
        pts.append(f'{x},{y:.0f}')
    return 'M0,' + str(H) + ' L' + ' L'.join(pts) + f' L{W},{H} Z'


def wave(rng, base, amp, freq):
    ph = rng.uniform(0, 6.28)
    d = f'M0,{H} L0,{base}'
    for x in range(0, W + 32, 32):
        y = base + amp * math.sin(x / W * freq * math.pi + ph) + amp * .35 * math.sin(x / W * freq * 2.3 * math.pi + ph * 1.7)
        d += f' L{x},{y:.0f}'
    return d + f' L{W},{H} Z'


def mountains(name, sky, layers, sun=None, stars=0, seed=1):
    rng = random.Random(seed)
    defs = lin('sky', sky)
    body = f'<rect width="{W}" height="{H}" fill="url(#sky)"/>'
    if stars:
        for _ in range(stars):
            x, y, r = rng.uniform(0, W), rng.uniform(0, H * .55), rng.uniform(.8, 2.4)
            body += f'<circle cx="{x:.0f}" cy="{y:.0f}" r="{r:.1f}" fill="#fff" opacity="{rng.uniform(.3, .9):.2f}"/>'
    if sun:
        cx, cy, r, color = sun
        defs += rad('glow', [(0, color, .55), (1, color, 0)])
        body += f'<circle cx="{cx}" cy="{cy}" r="{r * 4}" fill="url(#glow)"/><circle cx="{cx}" cy="{cy}" r="{r}" fill="{color}"/>'
    for i, (color, base, amp) in enumerate(layers):
        body += f'<path d="{ridge(rng, base, amp, 6)}" fill="{color}"/>'
    svg(name, defs, body)


def waves(name, bg, colors, seed=2):
    rng = random.Random(seed)
    defs = lin('bg', bg, 1, 1)
    body = f'<rect width="{W}" height="{H}" fill="url(#bg)"/>'
    n = len(colors)
    for i, c in enumerate(colors):
        body += f'<path d="{wave(rng, H * (.35 + .6 * i / n), 90 + 30 * i, 1.4 + .3 * i)}" fill="{c}"/>'
    svg(name, defs, body)


def blobs(name, bg, spots, seed=3):
    rng = random.Random(seed)
    defs = lin('bg', bg, 1, 1)
    body = f'<rect width="{W}" height="{H}" fill="url(#bg)"/>'
    for i, (color, cx, cy, r) in enumerate(spots):
        defs += rad(f'b{i}', [(0, color, .9), (.6, color, .35), (1, color, 0)])
        body += f'<ellipse cx="{cx * W}" cy="{cy * H}" rx="{r * W}" ry="{r * W * rng.uniform(.6, .9):.0f}" fill="url(#b{i})"/>'
    svg(name, defs, body)


def forest(name, sky, layers, seed=4):
    rng = random.Random(seed)
    defs = lin('sky', sky)
    body = f'<rect width="{W}" height="{H}" fill="url(#sky)"/>'
    for color, base, h in layers:
        d = f'M0,{H} L0,{base}'
        x = -40
        while x < W + 80:
            th = rng.uniform(.55, 1.0) * h
            w = th * rng.uniform(.38, .5)
            top = base - th
            d += f' L{x:.0f},{base} L{x + w / 2:.0f},{top:.0f} L{x + w:.0f},{base}'
            x += w * rng.uniform(.75, 1.3)
        body += f'<path d="{d} L{W},{H} Z" fill="{color}"/><rect y="{base - 1}" width="{W}" height="{H - base + 1}" fill="{color}"/>'
    svg(name, defs, body)


mountains('crepuscule', [(0, '#1b1f3b'), (.55, '#6b4a8c'), (1, '#f0a05a')],
          [('#3c2f5c', 980, 160), ('#2a2245', 1120, 130), ('#1a1630', 1260, 110), ('#0f0d1f', 1420, 80)],
          sun=(1660, 980, 90, '#ffd28a'), seed=11)
mountains('nuit-etoilee', [(0, '#05070f'), (.6, '#141a35'), (1, '#27305a')],
          [('#1c2445', 1100, 150), ('#121833', 1250, 120), ('#0a0e20', 1410, 90)], stars=260, seed=12)
mountains('matin-brumeux', [(0, '#dfe9f3'), (1, '#f7efe6')],
          [('#b9c8d8', 900, 170), ('#98abc1', 1040, 150), ('#7a8fa8', 1190, 120), ('#5d718b', 1360, 90)],
          sun=(800, 640, 70, '#fff4dc'), seed=13)
mountains('ambre', [(0, '#14161f'), (.7, '#3d2a07'), (1, '#e39b2d')],
          [('#2b1f0c', 1150, 140), ('#1d150a', 1300, 110), ('#14161f', 1450, 70)],
          sun=(1280, 1120, 120, '#f6c26b'), seed=14)
waves('ocean', [(0, '#0b3d5c'), (1, '#0ea5b7')], ['#0d5675', '#0f6d8c', '#1689a3', '#2ba3b8', '#57c0cc'], seed=21)
waves('lavande', [(0, '#efe7fb'), (1, '#c9b6f2')], ['#d9cbf6', '#c2abef', '#a98ae6', '#8f6ad9', '#7652c4'], seed=22)
waves('minuit', [(0, '#0e1018'), (1, '#1a1d29')], ['#161924', '#1c2030', '#23283b', '#2c3248'], seed=23)
blobs('galets', [(0, '#fbfaf7'), (1, '#efe9df')],
      [('#e39b2d', .2, .3, .32), ('#e0457b', .78, .25, .28), ('#3b82f6', .65, .8, .34), ('#2f9e6a', .15, .85, .25)], seed=31)
blobs('nebuleuse', [(0, '#07060f'), (1, '#120f24')],
      [('#8b5cf6', .3, .4, .38), ('#e0457b', .7, .35, .3), ('#0ea5b7', .55, .75, .33)], seed=32)
forest('foret', [(0, '#cfe3d4'), (1, '#f4efe2')],
       [('#a9c7b2', 1020, 200), ('#7ea58c', 1140, 260), ('#55806a', 1290, 330), ('#2e5644', 1450, 420), ('#173326', 1590, 520)], seed=41)


def horizon(seed=7):
    """Fond par défaut de Ruxen 0.3 « Horizon » : montagnes encre, lever ambre, lac."""
    rng = random.Random(seed)
    lake = 1080
    defs = lin('sky', [(0, '#0f1222'), (.45, '#2a2546'), (.78, '#a45e3a'), (1, '#f2b45c')])
    defs += lin('water', [(0, '#3a2c3a'), (1, '#0d0f1c')])
    defs += rad('glow', [(0, '#ffd08a', .75), (.4, '#f2a44f', .25), (1, '#f2a44f', 0)])
    body = f'<rect width="{W}" height="{lake}" fill="url(#sky)"/>'
    for _ in range(140):
        x, y = rng.uniform(0, W), rng.uniform(0, lake * .45)
        body += f'<circle cx="{x:.0f}" cy="{y:.0f}" r="{rng.uniform(.7, 2):.1f}" fill="#fff" opacity="{rng.uniform(.2, .7):.2f}"/>'
    body += f'<circle cx="1280" cy="{lake}" r="700" fill="url(#glow)"/><circle cx="1280" cy="{lake}" r="120" fill="#ffd9a0"/>'
    hills = ''
    for color, base, amp in [('#5a4560', 900, 150), ('#3d3050', 970, 120), ('#272238', 1030, 90), ('#17152a', 1075, 50)]:
        hills += f'<path d="{ridge(rng, base, amp, 5).replace(f"M0,{H}", f"M0,{lake}").replace(f"L{W},{H} Z", f"L{W},{lake} Z")}" fill="{color}"/>'
    body += hills
    body += f'<rect y="{lake}" width="{W}" height="{H - lake}" fill="url(#water)"/>'
    # Reflet : les collines retournées, très atténuées, et des reflets du soleil.
    body += f'<g transform="translate(0,{2 * lake}) scale(1,-1)" opacity=".28">{hills}</g>'
    for i in range(9):
        y = lake + 18 + i * 26
        w = 260 - i * 22
        body += f'<rect x="{1280 - w / 2:.0f}" y="{y}" width="{w}" height="5" rx="2.5" fill="#ffd9a0" opacity="{.55 - i * .05:.2f}"/>'
    svg('horizon', defs, body)


horizon()

print('\n'.join(sorted(p.name for p in OUT.glob('*.svg'))))
