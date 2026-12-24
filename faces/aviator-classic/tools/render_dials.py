#!/usr/bin/env python3
"""Pre-render the static dial of the Aviator Classic face, anti-aliased, per platform.

Classic 1940s aviator chronograph look: steel bezel, white tachymeter ring with a
red label, cream/white dial, bold black numerals, black minute track, three
subdials (plain at 12, yellow-ringed roundel at 9, tricolour arc at 6), date
window and arrow at 3, and a small generic aeroplane silhouette. No brand names
or logos.

Geometry must match src/c/aviator_classic.c (prv_* radius and offset helpers).
Usage: python3 tools/render_dials.py   -> resources/images/dial~<platform>.png
                                        and dial-dark~gabbro.png (dark mode)
       python3 tools/render_dials.py --preview out.png  (also draws sample hands)
"""
import math
import os
import sys
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
F_NUM = os.path.join(ROOT, 'resources/fonts/Barlow-ExtraBold.ttf')
F_SMALL = os.path.join(ROOT, 'resources/fonts/Barlow-SemiBold.ttf')
OUT = os.path.join(ROOT, 'resources/images')

SS = 8
TAU = 2 * math.pi

WHITE = (255, 255, 255)
BLACK = (0, 0, 0)
LGRAY = (170, 170, 170)
DGRAY = (85, 85, 85)
# The Round 2's colour e-paper is muted: FFAA00 shows as peach, so use pure
# yellow, which shows as a warm yellow.
YELLOW = (255, 255, 0)
YELLOW_L = (255, 255, 170)
BLUE = (0, 0, 170)
BLUE_L = (85, 85, 170)
RED = (255, 0, 0)
RED_L = (255, 85, 85)
RED_D = (170, 0, 0)
SKY = (0, 170, 255)
YELLOW_D = (170, 170, 0)
PALETTE_COLOR = [WHITE, BLACK, LGRAY, DGRAY, YELLOW, YELLOW_L, BLUE, BLUE_L, RED, RED_L, RED_D]
PALETTE_DARK = [WHITE, BLACK, LGRAY, DGRAY, YELLOW, YELLOW_D, BLUE, SKY, RED, RED_D]

PLATFORMS = {
    'gabbro': (260, 260, True, True),
    'chalk': (180, 180, True, True),
    'emery': (200, 228, False, True),
    'basalt': (144, 168, False, True),
    'diorite': (144, 168, False, False),
    'flint': (144, 168, False, False),
}

TACHY = [400, 300, 240, 200, 180, 160, 150, 140, 130, 120, 110, 100, 90, 85, 80, 75, 70, 65]


def geometry(w, h, is_round):
    R = min(w, h) // 2 - (0 if is_round else 2)
    band = R * 16 // 100          # steel + tachymeter ring
    r = R - band                  # dial radius
    off = r * 42 // 100           # subdial offset from centre
    sr = r * 27 // 100            # subdial radius
    return R, band, r, off, sr


class Canvas:
    def __init__(self, w, h, bg=WHITE):
        self.w, self.h, self.bg = w, h, bg
        self.img = Image.new('RGB', (w * SS, h * SS), bg)
        self.d = ImageDraw.Draw(self.img)
        self.cx, self.cy = w // 2 + 0.5, h // 2 + 0.5

    def P(self, a, rad, c=None):
        c = c or (self.cx, self.cy)
        return ((c[0] + math.sin(a) * rad) * SS, (c[1] - math.cos(a) * rad) * SS)

    def bar(self, a, r1, r2, col, width, c=None):
        p, q = self.P(a, r1, c), self.P(a, r2, c)
        dx, dy = q[0] - p[0], q[1] - p[1]
        ln = math.hypot(dx, dy) or 1
        nx, ny = -dy / ln * width * SS / 2, dx / ln * width * SS / 2
        self.d.polygon([(p[0] + nx, p[1] + ny), (q[0] + nx, q[1] + ny),
                        (q[0] - nx, q[1] - ny), (p[0] - nx, p[1] - ny)], fill=col)

    def disc(self, c, rad, col):
        self.d.ellipse([(c[0] - rad) * SS, (c[1] - rad) * SS, (c[0] + rad) * SS, (c[1] + rad) * SS], fill=col)

    def ring(self, c, rad, col, width, inner=None):
        self.disc(c, rad + width / 2, col)
        self.disc(c, rad - width / 2, inner if inner else self.bg)

    def arc(self, c, rad, width, a0, a1, col):
        # angles in degrees clockwise from 12
        o = rad * SS
        box = [c[0] * SS - o, c[1] * SS - o, c[0] * SS + o, c[1] * SS + o]
        self.d.arc(box, a0 - 90, a1 - 90, fill=col, width=int(width * SS))

    def text(self, s, font, c, col, anchor='mm'):
        self.d.text((c[0] * SS, c[1] * SS), s, font=font, fill=col, anchor=anchor)

    def text_on_arc(self, s, font, rad, a_start_deg, col, spacing=1.0):
        # Draw upright-ish characters following the circle, clockwise from a_start.
        a = math.radians(a_start_deg)
        for ch in s:
            bbox = font.getbbox(ch)
            cw = (bbox[2] - bbox[0]) / SS
            a += (cw / 2) / rad
            tile = Image.new('L', (font.size * 2, font.size * 2), 0)
            ImageDraw.Draw(tile).text((font.size, font.size), ch, font=font, fill=255, anchor='mm')
            tile = tile.rotate(-math.degrees(a), resample=Image.BICUBIC)
            x, y = self.P(a, rad)
            self.img.paste(Image.new('RGB', tile.size, col),
                           (int(x - tile.size[0] / 2), int(y - tile.size[1] / 2)), tile)
            a += (cw / 2 + 0.5 * spacing) / rad


def render(name, w, h, is_round, color, preview=None, dark=False):
    R, band, r, off, sr = geometry(w, h, is_round)
    big = r >= 100
    # Dark mode swaps ink and background; the greys swap too so they keep their weight.
    bg, ink = (BLACK, WHITE) if dark else (WHITE, BLACK)
    faint, strong = (DGRAY, LGRAY) if dark else (LGRAY, DGRAY)
    cv = Canvas(w, h, bg)
    c = (cv.cx, cv.cy)

    # Steel bezel and white tachymeter ring.
    steel = R * 4 // 100 + 1
    cv.disc(c, R + 2, LGRAY)
    cv.ring(c, R - steel + 1, strong, 1.0, inner=bg)
    cv.disc(c, R - steel, bg)
    cv.ring(c, r + 0.5, strong if big else faint, 1.2, inner=bg)
    # Tachymeter scale.
    tr_out = R - steel - 1
    small_font = ImageFont.truetype(F_SMALL, int((8.5 if big else 6.5) * SS))
    for v in TACHY:
        a = TAU * (3600 / v) / 60
        cv.bar(a, tr_out, tr_out - 3, ink, 1)
        if big:
            ang = a
            txt = str(v)
            x, y = cv.cx + math.sin(ang) * (tr_out - 9), cv.cy - math.cos(ang) * (tr_out - 9)
            tile = Image.new('L', (12 * SS * 2, 12 * SS), 0)
            ImageDraw.Draw(tile).text((tile.size[0] / 2, tile.size[1] / 2), txt, font=small_font, fill=255, anchor='mm')
            rot = -math.degrees(ang)
            if 90 < math.degrees(ang) < 270:
                rot += 180  # keep the bottom numbers readable
            tile = tile.rotate(rot, resample=Image.BICUBIC, expand=True)
            cv.img.paste(Image.new('RGB', tile.size, ink),
                         (int(x * SS - tile.size[0] / 2), int(y * SS - tile.size[1] / 2)), tile)
    # Triangle at 12 on the ring.
    t = band * 45 // 100
    y0 = cv.cy - tr_out
    cv.d.polygon([((cv.cx - t * 0.6) * SS, y0 * SS), ((cv.cx + t * 0.6) * SS, y0 * SS),
                  (cv.cx * SS, (y0 + t) * SS)], fill=strong)
    if big:
        lab = ImageFont.truetype(F_SMALL, int(9 * SS))
        cv.text_on_arc('TACHYMETER', lab, tr_out - 7.5, 8, (RED if dark else RED_D) if color else ink)

    # Minute track and hour batons.
    for i in range(60):
        a = TAU * i / 60
        if i % 5:
            cv.bar(a, r - 1.5, r - (5 if big else 4), ink, 1 if big else 0.9)
        else:
            cv.bar(a, r - 1.5, r - (11 if big else 7), ink, 3 if big else 2)

    # Numerals (3 is replaced by the date window).
    nfont = ImageFont.truetype(F_NUM, int((31 if big else (21 if r >= 70 else 17)) * SS))
    nr = r - (27 if big else 18)
    for hr in range(1, 13):
        if hr == 3:
            continue
        a = TAU * hr / 12
        x, y = cv.cx + math.sin(a) * nr, cv.cy - math.cos(a) * nr
        cv.text(str(hr), nfont, (x, y + (1 if big else 0.5)), ink)

    # Arrow at 3 pointing to the date.
    ax = cv.cx + r * 70 // 100
    s = 7 if big else 5
    cv.d.polygon([((ax + s) * SS, (cv.cy - s * 0.7) * SS), ((ax + s) * SS, (cv.cy + s * 0.7) * SS),
                  (ax * SS, cv.cy * SS)], fill=ink)
    # Date window.
    dw, dh = (20, 22) if big else (14, 16)
    dx = w // 2 + r * 47 // 100 - dw // 2
    dy = h // 2 - dh // 2
    cv.d.rectangle([(dx - 1) * SS, (dy - 1) * SS, (dx + dw + 1) * SS - 1, (dy + dh + 1) * SS - 1], fill=strong)
    cv.d.rectangle([dx * SS, dy * SS, (dx + dw) * SS - 1, (dy + dh) * SS - 1], fill=bg)
    # Small generic aeroplane above the date window (front view).
    if big:
        px, py = w // 2 + r * 42 // 100 + 0.5, h // 2 - r * 18 // 100 + 0.5
        k = 1.0
        cv.d.polygon([((px - 17 * k) * SS, (py + 0.5) * SS), ((px + 17 * k) * SS, (py + 0.5) * SS),
                      ((px + 17 * k) * SS, (py + 1.6) * SS), ((px - 17 * k) * SS, (py + 1.6) * SS)], fill=ink)
        cv.disc((px, py + 1), 2.6, ink)                        # fuselage
        cv.d.polygon([((px - 5) * SS, (py - 4.5) * SS), ((px + 5) * SS, (py - 4.5) * SS),
                      ((px + 5) * SS, (py - 3.7) * SS), ((px - 5) * SS, (py - 3.7) * SS)], fill=ink)  # tailplane
        cv.d.polygon([((px - 0.6) * SS, (py - 8) * SS), ((px + 0.6) * SS, (py - 8) * SS),
                      ((px + 0.6) * SS, (py - 1) * SS), ((px - 0.6) * SS, (py - 1) * SS)], fill=ink)  # fin
        cv.d.polygon([((px - 1.0) * SS, (py + 3) * SS), ((px + 1.0) * SS, (py + 3) * SS),
                      ((px + 1.6) * SS, (py + 6.5) * SS), ((px - 1.6) * SS, (py + 6.5) * SS)], fill=ink)  # gear
        cv.disc((px - 8, py + 2.2), 1.3, ink)
        cv.disc((px + 8, py + 2.2), 1.3, ink)

    # Subdials.
    top, left, bottom = (cv.cx, cv.cy - off), (cv.cx - off, cv.cy), (cv.cx, cv.cy + off)
    tick_font = ImageFont.truetype(F_SMALL, int((8 if big else 6) * SS))

    def plain_subdial(sc):
        cv.disc(sc, sr + 2, bg)
        cv.ring(sc, sr, faint if big else strong, 1.2)
        for i in range(60 if big else 12):
            n = 60 if big else 12
            a = TAU * i / n
            major = (i % 5 == 0) if big else (i % 3 == 0)
            cv.bar(a, sr - 1.2, sr - ((5 if big else 4) if major else 3), ink if major else strong,
                   (1.4 if big else 1) if major else 0.8, sc)

    plain_subdial(top)
    plain_subdial(bottom)
    # Tricolour arc on the bottom subdial.
    if color:
        rr = sr - 1.8
        cv.arc(bottom, rr, 2.4 if big else 1.8, -30, 0, SKY if dark else BLUE)
        cv.arc(bottom, rr, 2.4 if big else 1.8, 60, 90, RED)

    # Roundel subdial at 9: yellow ring with 60/15/30/45, concentric centre.
    cv.disc(left, sr + 2, bg)
    cv.disc(left, sr, YELLOW if color else WHITE)
    if not color:
        cv.ring(left, sr, BLACK, 1)
    for i in range(12):
        a = TAU * i / 12
        cv.bar(a, sr - 1, sr - (4 if i % 3 == 0 else 2.5), BLACK, 1.2 if i % 3 == 0 else 0.8, left)
    if big:
        for lbl, i in (('60', 0), ('15', 1), ('30', 2), ('45', 3)):
            a = TAU * i / 4
            x, y = left[0] + math.sin(a) * (sr - 8.5), left[1] - math.cos(a) * (sr - 8.5)
            cv.text(lbl, tick_font, (x, y + 0.5), BLACK)
    rr = sr * (52 if big else 60) // 100
    # Plain navy centre. (A national-insignia roundel is avoided because the
    # published face must not use protected marks.)
    cv.disc(left, rr, BLUE if color else BLACK)

    img = cv.img
    if preview:
        return img
    small = img.resize((w, h), Image.LANCZOS)
    pal = PALETTE_DARK if dark else PALETTE_COLOR if color else [WHITE, BLACK]
    if not color:
        small = small.convert('L').point(lambda v: 255 if v >= 128 else 0).convert('RGB')
    px = small.load()
    cache = {}
    for y in range(h):
        for x in range(w):
            p = px[x, y]
            if p not in cache:
                cache[p] = min(pal, key=lambda q: sum((p[i] - q[i]) ** 2 for i in range(3)))
            px[x, y] = cache[p]
    out = Image.new('P', (w, h))
    flat = []
    for col in pal:
        flat += list(col)
    out.putpalette(flat + [0] * (768 - len(flat)))
    idx = {col: i for i, col in enumerate(pal)}
    op = out.load()
    for y in range(h):
        for x in range(w):
            op[x, y] = idx[px[x, y]]
    path = os.path.join(OUT, f'dial{"-dark" if dark else ""}~{name}.png')
    out.save(path, optimize=True, bits=4 if color else 1)
    return path


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for n, spec in PLATFORMS.items():
        print(render(n, *spec))
    print(render('gabbro', *PLATFORMS['gabbro'], dark=True))
