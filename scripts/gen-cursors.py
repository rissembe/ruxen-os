#!/usr/bin/env python3
"""Génère le thème de curseurs « Ruxen » (format Xcursor), sans dépendance.

Formes vectorielles définies sur une grille 32×32, rendues en 24/32/48/64 px :
encre #14161f, contour blanc net, ombre douce ; accent ambre pour l'attente.
Usage : scripts/gen-cursors.py [dossier de sortie]
"""
import math, os, struct, sys

INK = (0x14, 0x16, 0x1f)
AMBER = (0xe3, 0x9b, 0x2d)
SIZES = (24, 32, 48, 64)
SS = 4  # suréchantillonnage par axe

# ---- Primitives (coordonnées sur 32 unités) ----
def poly(points):
    def inside(x, y):
        c = False
        n = len(points)
        for i in range(n):
            x1, y1 = points[i]; x2, y2 = points[(i + 1) % n]
            if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
                c = not c
        return c
    return inside

def circle(cx, cy, r):
    return lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r

def ring(cx, cy, r1, r2, a0=None, a1=None):
    def inside(x, y):
        d = (x - cx) ** 2 + (y - cy) ** 2
        if not (r1 * r1 <= d <= r2 * r2):
            return False
        if a0 is None:
            return True
        a = math.degrees(math.atan2(y - cy, x - cx)) % 360
        return (a - a0) % 360 <= (a1 - a0) % 360
    return inside

def rrect(x0, y0, x1, y1, r):
    def inside(x, y):
        if not (x0 <= x <= x1 and y0 <= y <= y1):
            return False
        cx = min(max(x, x0 + r), x1 - r); cy = min(max(y, y0 + r), y1 - r)
        return (x - cx) ** 2 + (y - cy) ** 2 <= r * r
    return inside

def union(*fs):
    return lambda x, y: any(f(x, y) for f in fs)

def rotate(f, deg, cx=16, cy=16):
    a = math.radians(-deg); ca, sa = math.cos(a), math.sin(a)
    return lambda x, y: f(cx + (x - cx) * ca - (y - cy) * sa, cy + (x - cx) * sa + (y - cy) * ca)

def double_arrow():
    # Flèche double horizontale centrée.
    return poly([(4, 16), (10, 10), (10, 14), (22, 14), (22, 10), (28, 16),
                 (22, 22), (22, 18), (10, 18), (10, 22)])

ARROW = poly([(5, 3), (5, 25), (10.2, 20.2), (13.6, 28), (17.4, 26.4), (14, 18.8), (21, 18.8)])
HAND = union(
    rrect(11, 2.5, 15.6, 18, 2.3),                 # index
    rrect(8.5, 13.5, 24, 28, 4.5),                 # paume
    rrect(15.2, 11.5, 19, 18, 1.9),                # majeur
    rrect(18.8, 12.8, 22.4, 19, 1.8),              # annulaire
    rrect(21.6, 14.6, 24.4, 20, 1.4),              # auriculaire
    poly([(9.5, 18), (5, 13.8), (3.4, 15.6), (8, 24)]),  # pouce
)
IBEAM = union(rrect(15, 6, 17, 26, .5), rrect(11.5, 4.5, 20.5, 6.5, .9), rrect(11.5, 25.5, 20.5, 27.5, .9))
CROSS = union(rrect(15.2, 4, 16.8, 28, .4), rrect(4, 15.2, 28, 16.8, .4))
NOT_ALLOWED = union(ring(16, 16, 8, 11), rotate(rrect(5.5, 14.6, 26.5, 17.4, .5), 45))
def move_arrow():
    return poly([(3, 16), (8, 11.5), (8, 14.6), (24, 14.6), (24, 11.5), (29, 16),
                 (24, 20.5), (24, 17.4), (8, 17.4), (8, 20.5)])
MOVE = union(move_arrow(), rotate(move_arrow(), 90))

def shapes():
    """nom → (forme encre, forme ambre | None, hotspot, images d'animation)"""
    s = {
        "default": (ARROW, None, (5, 3)),
        "pointer": (HAND, None, (13.3, 2.8)),
        "text": (IBEAM, None, (16, 16)),
        "crosshair": (CROSS, None, (16, 16)),
        "not-allowed": (NOT_ALLOWED, None, (16, 16)),
        "move": (MOVE, None, (16, 16)),
        "ew-resize": (double_arrow(), None, (16, 16)),
        "ns-resize": (rotate(double_arrow(), 90), None, (16, 16)),
        "nwse-resize": (rotate(double_arrow(), 45), None, (16, 16)),
        "nesw-resize": (rotate(double_arrow(), -45), None, (16, 16)),
    }
    return s

def animated(name):
    frames = []
    for i in range(12):
        a0 = i * 30
        if name == "wait":
            ink = ring(16, 16, 7.5, 11)
            accent = ring(16, 16, 7.5, 11, a0, a0 + 110)
            frames.append((ink, accent, (16, 16)))
        else:  # progress : flèche + petit anneau
            ink = union(ARROW, ring(23.5, 23.5, 3.6, 6.2))
            accent = ring(23.5, 23.5, 3.6, 6.2, a0, a0 + 120)
            frames.append((ink, accent, (5, 3)))
    return frames

# ---- Rendu ----
def coverage(f, size):
    k = 32 / size
    out = [0.0] * (size * size)
    step = 1 / SS
    for py in range(size):
        for px in range(size):
            hit = 0
            for sy in range(SS):
                for sx in range(SS):
                    if f((px + (sx + .5) * step) * k, (py + (sy + .5) * step) * k):
                        hit += 1
            out[py * size + px] = hit / (SS * SS)
    return out

def dilate(mask, size, r):
    ri = int(math.ceil(r))
    offs = [(dx, dy, max(0.0, min(1.0, r + .5 - math.hypot(dx, dy))))
            for dy in range(-ri, ri + 1) for dx in range(-ri, ri + 1)
            if math.hypot(dx, dy) <= r + .5]
    out = [0.0] * (size * size)
    for y in range(size):
        for x in range(size):
            m = 0.0
            for dx, dy, w in offs:
                xx, yy = x + dx, y + dy
                if 0 <= xx < size and 0 <= yy < size:
                    v = mask[yy * size + xx] * w
                    if v > m:
                        m = v
            out[y * size + x] = m
    return out

def blur(mask, size, r):
    r = max(1, int(r))
    def box(src, horiz):
        dst = [0.0] * (size * size)
        for a in range(size):
            for b in range(size):
                t = 0.0
                for d in range(-r, r + 1):
                    bb = b + d
                    if 0 <= bb < size:
                        t += src[a * size + bb] if horiz else src[bb * size + a]
                if horiz:
                    dst[a * size + b] = t / (2 * r + 1)
                else:
                    dst[b * size + a] = t / (2 * r + 1)
        return dst
    m = mask
    for _ in range(2):
        m = box(box(m, True), False)
    return m

def render(ink_f, accent_f, size):
    ink = coverage(ink_f, size)
    accent = coverage(accent_f, size) if accent_f else [0.0] * (size * size)
    body = [max(a, b) for a, b in zip(ink, accent)]
    outline = dilate(body, size, size / 32 * 1.5)
    shadow = blur(outline, size, size / 32 * 1.2)
    off = max(1, size // 24)
    px = []
    for y in range(size):
        for x in range(size):
            i = y * size + x
            sy = y - off
            sh = shadow[sy * size + x] * .32 if sy >= 0 else 0.0
            # Composition (non prémultipliée puis prémultipliée).
            r = g = b = 0.0; a = sh
            def over(cr, cg, cb, ca):
                nonlocal r, g, b, a
                na = ca + a * (1 - ca)
                if na > 0:
                    r = (cr * ca + r * a * (1 - ca)) / na
                    g = (cg * ca + g * a * (1 - ca)) / na
                    b = (cb * ca + b * a * (1 - ca)) / na
                a = na
            over(255, 255, 255, outline[i])
            over(*INK, ink[i])
            over(*AMBER, accent[i])
            ai = int(round(a * 255))
            px.append((ai << 24) | (int(r * a + .5) << 16) | (int(g * a + .5) << 8) | int(b * a + .5))
    return px

def xcursor(images):
    """images : liste de (taille, xhot, yhot, délai, pixels)."""
    ntoc = len(images)
    header = struct.pack("<4sIII", b"Xcur", 16, 0x10000, ntoc)
    pos = 16 + ntoc * 12
    toc = b""; chunks = b""
    for size, xh, yh, delay, pixels in images:
        toc += struct.pack("<III", 0xfffd0002, size, pos)
        chunk = struct.pack("<IIIIIIIII", 36, 0xfffd0002, size, 1, size, size, xh, yh, delay)
        chunk += struct.pack("<%dI" % len(pixels), *pixels)
        chunks += chunk; pos += len(chunk)
    return header + toc + chunks

ALIASES = {
    "default": ["left_ptr", "arrow", "top_left_arrow", "X_cursor", "context-menu", "help", "question_arrow", "copy", "alias", "dnd-copy", "dnd-move", "dnd-link", "dnd-none", "default"],
    "pointer": ["hand1", "hand2", "pointing_hand", "grab", "grabbing", "openhand", "closedhand", "fleur-grab", "e29285e634086352946a0e7090d73106", "9d800788f1b08800ae810202380a0822"],
    "text": ["xterm", "ibeam", "vertical-text"],
    "crosshair": ["cross", "tcross", "cell", "plus"],
    "not-allowed": ["no-drop", "circle", "forbidden", "crossed_circle", "03b6e0fcb3499374a867c041f52298f0"],
    "move": ["fleur", "all-scroll", "size_all"],
    "ew-resize": ["sb_h_double_arrow", "h_double_arrow", "e-resize", "w-resize", "col-resize", "left_side", "right_side", "size_hor", "split_h", "14fef782d02440884392942c11205230"],
    "ns-resize": ["sb_v_double_arrow", "v_double_arrow", "n-resize", "s-resize", "row-resize", "top_side", "bottom_side", "size_ver", "split_v", "2870a09082c103050810ffdffffe0204"],
    "nwse-resize": ["bottom_right_corner", "top_left_corner", "nw-resize", "se-resize", "size_fdiag", "c7088f0f3e6c8088236ef8e1e3e70000"],
    "nesw-resize": ["bottom_left_corner", "top_right_corner", "ne-resize", "sw-resize", "size_bdiag", "fcf1c3c7cd4491d801f1e1c78f100000"],
    "wait": ["watch", "clock"],
    "progress": ["left_ptr_watch", "half-busy", "08e8e1c95fe2fc01f976f1e063a24ccd", "3ecb610c1bf2410f44200f48c40d3599"],
}

def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "userland/desktop/config/usr/share/icons/Ruxen"
    cdir = os.path.join(out, "cursors")
    os.makedirs(cdir, exist_ok=True)
    with open(os.path.join(out, "index.theme"), "w") as f:
        # Le thème porte aussi les glyphes de fenêtre (scalable/actions).
        f.write("[Icon Theme]\nName=Ruxen\nComment=Curseurs et glyphes de fenêtre Ruxen OS\n"
                "Inherits=Adwaita,hicolor\nDirectories=scalable/actions\n\n"
                "[scalable/actions]\nContext=Actions\nSize=16\nMinSize=8\nMaxSize=512\nType=Scalable\n")
    jobs = {k: [v] for k, v in shapes().items()}
    jobs["wait"] = animated("wait"); jobs["progress"] = animated("progress")
    for name, frames in jobs.items():
        images = []
        for size in SIZES:
            for ink, accent, (hx, hy) in frames:
                k = size / 32
                images.append((size, int(round(hx * k)), int(round(hy * k)), 60 if len(frames) > 1 else 0, render(ink, accent, size)))
        with open(os.path.join(cdir, name), "wb") as f:
            f.write(xcursor(images))
        for alias in ALIASES.get(name, []):
            if alias == name:
                continue
            p = os.path.join(cdir, alias)
            if os.path.lexists(p):
                os.remove(p)
            os.symlink(name, p)
        print("curseur", name, len(images), "images")

if __name__ == "__main__":
    main()
