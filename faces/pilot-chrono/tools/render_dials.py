#!/usr/bin/env python3
"""Pre-render the static part of the dial as an anti-aliased bitmap per platform.

Pebble draws text with 1-bit fonts and fills paths without anti-aliasing, so a
dial drawn at runtime looks jagged. This script draws everything that never
moves (bezel, minute track, batons, numerals, subdial rings, date frame) at 8x
size, scales it down with a proper filter, and snaps every pixel to a small
Pebble palette. The face then blits one bitmap per redraw, which is both
sharper and cheaper than drawing ~150 primitives.

Geometry must match prv_screen_radius / prv_dial_radius and the offsets in
src/c/pilot_chrono.c.

Usage: python3 tools/render_dials.py   (writes resources/images/dial~<platform>.png
                                        and dial-light~gabbro.png for light mode)
"""
import math
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
FONT = os.path.join(ROOT, 'resources/fonts/BarlowSemiCondensed-Bold.ttf')
OUT = os.path.join(ROOT, 'resources/images')

SS = 8  # supersampling factor
TAU = 2 * math.pi

BLACK = (0, 0, 0)
DGRAY = (85, 85, 85)
LGRAY = (170, 170, 170)
WHITE = (255, 255, 255)
TEAL = (0, 170, 170)
TEAL_DIM = (0, 85, 85)
# Palette the image is snapped to. The two teal entries are swapped for the
# user's accent colour at runtime.
PALETTE_COLOR = [BLACK, DGRAY, LGRAY, WHITE, TEAL, TEAL_DIM]
PALETTE_BW = [BLACK, WHITE]

PLATFORMS = {
    # name: (width, height, round, color)
    'gabbro': (260, 260, True, True),
    'chalk': (180, 180, True, True),
    'emery': (200, 228, False, True),
    'basalt': (144, 168, False, True),
    'diorite': (144, 168, False, False),
    'flint': (144, 168, False, False),
}


def geometry(w, h, is_round):
    R = min(w, h) // 2 - (0 if is_round else 2)
    r = R - R * 9 // 100
    return R, r


def render(name, w, h, is_round, color, light=False):
    R, r = geometry(w, h, is_round)
    big = r >= 100
    teal = TEAL if color else WHITE
    grey_line = DGRAY if color else WHITE
    silver = LGRAY if color else WHITE

    img = Image.new('RGB', (w * SS, h * SS), BLACK)
    d = ImageDraw.Draw(img)
    # Pebble's integer point (x, y) is the centre of pixel x, y.
    cx, cy = w // 2 + 0.5, h // 2 + 0.5

    def P(a, rad, c=(cx, cy)):
        return ((c[0] + math.sin(a) * rad) * SS, (c[1] - math.cos(a) * rad) * SS)

    def line(a, r1, r2, col, width, c=(cx, cy)):
        p, q = P(a, r1, c), P(a, r2, c)
        # Rectangle-shaped stroke with square ends looks crisper than PIL's line.
        dx, dy = q[0] - p[0], q[1] - p[1]
        ln = math.hypot(dx, dy) or 1
        nx, ny = -dy / ln * width * SS / 2, dx / ln * width * SS / 2
        d.polygon([(p[0] + nx, p[1] + ny), (q[0] + nx, q[1] + ny),
                   (q[0] - nx, q[1] - ny), (p[0] - nx, p[1] - ny)], fill=col)

    def ring(c, rad, col, width):
        o = (rad + width / 2) * SS
        i = (rad - width / 2) * SS
        d.ellipse([c[0] * SS - o, c[1] * SS - o, c[0] * SS + o, c[1] * SS + o], fill=col)
        d.ellipse([c[0] * SS - i, c[1] * SS - i, c[0] * SS + i, c[1] * SS + i], fill=BLACK)

    def disc(c, rad, col):
        d.ellipse([(c[0] - rad) * SS, (c[1] - rad) * SS, (c[0] + rad) * SS, (c[1] + rad) * SS], fill=col)

    if not is_round:
        ring((cx, cy), R, grey_line, 1)

    # Bezel scale.
    for i in range(60):
        a = TAU * i / 60
        if i % 5:
            line(a, R - 3, R - 5.5, silver, 1)
        else:
            line(a, R - 1.5, R - 6.5, WHITE, 2)
    ring((cx, cy), r + 1, grey_line, 1.6 if big else 1.2)

    # Minute track.
    for i in range(60):
        if i % 5:
            line(TAU * i / 60, r - 2, r - (8 if big else 5), teal, 1.2 if big else 1)
    # Hour batons, longer at 3, 6 and 9.
    for hr in range(1, 12):
        ln = (18 if big else 12) if hr % 3 == 0 else (11 if big else 7)
        line(TAU * hr / 12, r - 3, r - 3 - ln, WHITE, 4 if big else 3)

    # Triangle and dots at 12.
    tw, th, top = (9, 17, r - 3) if big else (6, 12, r - 3)
    d.polygon([((cx - tw) * SS, (cy - top) * SS), ((cx + tw) * SS, (cy - top) * SS),
               (cx * SS, (cy - top + th) * SS)], fill=WHITE)
    off = TAU * 18 / 1000
    for a in (off, -off):
        x, y = cx + math.sin(a) * (r - 7), cy - math.cos(a) * (r - 7)
        disc((x, y), 3 if big else 2, WHITE)

    # Numerals.
    size = 34 if big else (22 if r >= 80 else 17)
    font = ImageFont.truetype(FONT, size * SS)
    nr = r - (36 if big else 24)
    for hr, label in {1: '1', 2: '2', 4: '4', 5: '5', 7: '7', 8: '8', 10: '10', 11: '11'}.items():
        a = TAU * hr / 12
        x, y = cx + math.sin(a) * nr, cy - math.cos(a) * nr
        d.text((x * SS, y * SS), label, font=font, fill=WHITE, anchor='mm')

    # Subdial rings and ticks (contents are drawn at runtime).
    o = r * 41 // 100
    sr = r * 26 // 100
    for c in [(cx, cy - o), (cx - o, cy), (cx, cy + o)]:
        ring(c, sr, grey_line, 1.2 if big else 1)
        for i in range(12):
            major = i % 3 == 0
            ln = (7 if big else 5) if major else (4 if big else 3)
            line(TAU * i / 12, sr - 2, sr - ln, WHITE, (2 if big else 1.5) if major else 1, c)

    # Day/date frame (text is drawn at runtime).
    bh, dw, nw, gap = (24, 40, 26, 2) if big else (17, 28, 18, 2)
    total = dw + gap + nw
    dcx = w // 2 + r * 50 // 100
    x0 = dcx - total // 2
    y0 = h // 2 - bh // 2
    for bx, bwid in [(x0, dw), (x0 + dw + gap, nw)]:
        d.rectangle([bx * SS, y0 * SS, (bx + bwid) * SS - 1, (y0 + bh) * SS - 1],
                    outline=grey_line, width=SS)

    small = img.resize((w, h), Image.LANCZOS)
    pal = PALETTE_COLOR if color else PALETTE_BW
    if not color:
        small = small.convert('L').point(lambda v: 255 if v >= 128 else 0).convert('RGB')
    px = small.load()
    for y in range(h):
        for x in range(w):
            p = px[x, y]
            px[x, y] = min(pal, key=lambda q: sum((p[i] - q[i]) ** 2 for i in range(3)))

    out = Image.new('P', (w, h))
    flat = []
    for c in pal:
        # Light mode is the same dial with the greys swapped. The teals stay, since
        # the face finds them by colour and swaps in the accent.
        flat += [255 - v for v in c] if light and c not in (TEAL, TEAL_DIM) else list(c)
    out.putpalette(flat + [0] * (768 - len(flat)))
    idx = {c: i for i, c in enumerate(pal)}
    op = out.load()
    for y in range(h):
        for x in range(w):
            op[x, y] = idx[px[x, y]]
    if is_round:
        # Pixels outside the round screen are never shown.
        m = Image.new('L', (w, h), 0)
        ImageDraw.Draw(m).ellipse([0, 0, w - 1, h - 1], fill=255)
        out.paste(0, mask=Image.eval(m, lambda v: 255 - v))
    path = os.path.join(OUT, f'dial{"-light" if light else ""}~{name}.png')
    out.save(path, optimize=True, bits=4 if color else 1)
    return path


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for n, spec in PLATFORMS.items():
        print(render(n, *spec))
    print(render('gabbro', *PLATFORMS['gabbro'], light=True))
