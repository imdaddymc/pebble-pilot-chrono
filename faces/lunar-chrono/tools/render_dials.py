#!/usr/bin/env python3
"""Pre-render the static dial of the Lunar Chrono face, anti-aliased (Round 2 only).

Classic 1960s manual-wind chronograph look: thin steel case edge, black bezel with
a white tachymeter scale, matte black dial, white baton hour markers, a fine
minute/seconds track and three recessed subdials at 3, 6 and 9. No brand names
or logos: the only words are the generic "TACHYMETER" and "CHRONOGRAPH".

Geometry must match src/c/lunar_chrono.c (prv_* radius and offset helpers).
Usage: python3 tools/render_dials.py                 -> resources/images/dial.png and
                                                 dial-light.png (light mode)
       python3 tools/render_dials.py --preview DIR   -> also writes mock previews with hands
"""
import math
import os
import sys
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
F_BOLD = os.path.join(ROOT, 'resources/fonts/Barlow-Bold.ttf')
F_SEMI = os.path.join(ROOT, 'resources/fonts/Barlow-SemiBold.ttf')
OUT = os.path.join(ROOT, 'resources/images')

SS = 8
TAU = 2 * math.pi

WHITE = (255, 255, 255)
BLACK = (0, 0, 0)
LGRAY = (170, 170, 170)
DGRAY = (85, 85, 85)
PALETTE = [BLACK, DGRAY, LGRAY, WHITE]

W = H = 260

# Tachymeter: labelled values and the minor ticks between them.
TACHY_LABELS = [500, 400, 300, 250, 200, 175, 150, 125, 110, 100, 90, 80, 70, 60]
TACHY_MINOR = ([450, 350] + list(range(275, 200, -25)) + list(range(190, 100, -10))
               + list(range(95, 60, -5)))


def geometry():
    R = W // 2                    # screen radius
    band = R * 16 // 100          # case edge + bezel
    r = R - band                  # dial radius
    off = r * 45 // 100           # subdial offset from centre
    sr = r * 28 // 100            # subdial radius
    return R, band, r, off, sr


class Canvas:
    def __init__(self):
        self.img = Image.new('RGB', (W * SS, H * SS), BLACK)
        self.d = ImageDraw.Draw(self.img)
        self.cx, self.cy = W // 2 + 0.5, H // 2 + 0.5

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
        self.d.ellipse([(c[0] - rad) * SS, (c[1] - rad) * SS,
                        (c[0] + rad) * SS, (c[1] + rad) * SS], fill=col)

    def ring(self, c, rad, col, width, inner=BLACK):
        self.disc(c, rad + width / 2, col)
        self.disc(c, rad - width / 2, inner)

    def text(self, s, font, c, col, anchor='mm'):
        self.d.text((c[0] * SS, c[1] * SS), s, font=font, fill=col, anchor=anchor)

    def radial_text(self, s, font, a, rad, col):
        # Text centred at angle a, rotated to follow the ring, flipped on the
        # lower half so it still reads upright.
        x, y = self.P(a, rad)
        tile = Image.new('L', (font.size * 4, font.size * 2), 0)
        ImageDraw.Draw(tile).text((tile.size[0] / 2, tile.size[1] / 2), s, font=font,
                                  fill=255, anchor='mm')
        deg = math.degrees(a) % 360
        rot = -deg + (180 if 90 < deg < 270 else 0)
        tile = tile.rotate(rot, resample=Image.BICUBIC, expand=True)
        self.img.paste(Image.new('RGB', tile.size, col),
                       (int(x - tile.size[0] / 2), int(y - tile.size[1] / 2)), tile)

    def text_on_arc(self, s, font, rad, a_center_deg, col, spacing=1.0):
        widths = []
        for ch in s:
            bb = font.getbbox(ch)
            widths.append((bb[2] - bb[0]) / SS if ch != ' ' else font.size / SS * 0.3)
        total = sum(widths) + spacing * (len(s) - 1)
        a = math.radians(a_center_deg) - (total / 2) / rad
        for ch, cw in zip(s, widths):
            a += (cw / 2) / rad
            tile = Image.new('L', (font.size * 2, font.size * 2), 0)
            ImageDraw.Draw(tile).text((font.size, font.size), ch, font=font, fill=255, anchor='mm')
            tile = tile.rotate(-math.degrees(a), resample=Image.BICUBIC)
            x, y = self.P(a, rad)
            self.img.paste(Image.new('RGB', tile.size, col),
                           (int(x - tile.size[0] / 2), int(y - tile.size[1] / 2)), tile)
            a += (cw / 2 + spacing) / rad


def tachy_angle(v):
    return TAU * (3600 / v) / 60


def render_hires():
    R, band, r, off, sr = geometry()
    cv = Canvas()
    c = (cv.cx, cv.cy)

    # Polished case edge, then the black bezel insert.
    cv.disc(c, R + 2, LGRAY)
    cv.disc(c, R - 2.2, DGRAY)
    cv.disc(c, R - 3, BLACK)
    # Bezel / dial boundary (the crystal's edge reads as a thin grey ring).
    cv.ring(c, r + 1, DGRAY, 1.4)

    # Tachymeter scale, white on black.
    t_out = R - 4
    num_font = ImageFont.truetype(F_SEMI, int(9.5 * SS))
    for v in TACHY_MINOR:
        cv.bar(tachy_angle(v), t_out, t_out - 2.5, LGRAY, 0.9)
    for v in TACHY_LABELS:
        a = tachy_angle(v)
        cv.bar(a, t_out, t_out - 3.5, WHITE, 1.3)
        cv.radial_text(str(v), num_font, a, t_out - 10.5, WHITE)
    # Dot at 60 (12 o'clock) and the scale name in the gap before 500.
    cv.disc((cv.cx, cv.cy - (t_out - 1.8)), 1.8, WHITE)
    lab = ImageFont.truetype(F_SEMI, int(8.5 * SS))
    cv.text_on_arc('TACHYMETER', lab, t_out - 9, math.degrees(tachy_angle(500)) / 2 + 1, WHITE,
                   spacing=0.9)

    # Minute / seconds track: fine fifth-of-a-second ticks are too dense for
    # 260 px, so quarter seconds are suggested with a thin ring and 60 ticks.
    cv.ring(c, r - 1.5, DGRAY, 0.9)
    for i in range(240):
        if i % 4:
            cv.bar(TAU * i / 240, r - 1.5, r - 3.2, DGRAY, 0.6)
    for i in range(60):
        a = TAU * i / 60
        cv.bar(a, r - 1.0, r - (6 if i % 5 == 0 else 4.5), WHITE, 1.1)

    # Hour batons: long white bars with a lume stripe (grey edge).
    for h in range(12):
        a = TAU * h / 12
        r1, r2 = r - 8, r - 27
        if h == 0:
            # Double baton at 12.
            for dx in (-3.6, 3.6):
                p0 = (cv.cx + dx, cv.cy - r1)
                cv.d.rectangle([(p0[0] - 2.2) * SS, p0[1] * SS, (p0[0] + 2.2) * SS,
                                (cv.cy - r2) * SS], fill=LGRAY)
                cv.d.rectangle([(p0[0] - 1.3) * SS, (p0[1] + 0.8) * SS, (p0[0] + 1.3) * SS,
                                (cv.cy - r2 - 0.8) * SS], fill=WHITE)
            continue
        cv.bar(a, r1, r2, LGRAY, 5.0)
        cv.bar(a, r1 - 0.8, r2 + 0.8, WHITE, 3.4)

    # Upper dial print.
    small = ImageFont.truetype(F_BOLD, int(9 * SS))
    cv.text('CHRONOGRAPH', small, (cv.cx, cv.cy - r * 53 / 100), LGRAY)

    # Recessed subdials at 3, 6 and 9: grey rim, white ticks.
    for sc in ((cv.cx + off, cv.cy), (cv.cx, cv.cy + off), (cv.cx - off, cv.cy)):
        cv.disc(sc, sr + 2.2, BLACK)
        cv.ring(sc, sr + 0.6, DGRAY, 1.6)
        cv.ring(sc, sr * 0.62, (40, 40, 40), 0.8)   # faint concentric grain
        for i in range(60):
            a = TAU * i / 60
            if i % 5 == 0:
                cv.bar(a, sr - 0.5, sr - 4.5, WHITE, 1.2, sc)
            else:
                cv.bar(a, sr - 0.5, sr - 2.6, LGRAY, 0.7, sc)
    return cv.img


def quantize(img):
    small = img.resize((W, H), Image.LANCZOS)
    px = small.load()
    cache = {}
    for y in range(H):
        for x in range(W):
            p = px[x, y]
            if p not in cache:
                cache[p] = min(PALETTE, key=lambda q: sum((p[i] - q[i]) ** 2 for i in range(3)))
            px[x, y] = cache[p]
    return small


def lighten(small):
    """Light mode: the same dial with its greys swapped, inside the unchanged black bezel."""
    out = small.copy()
    px = out.load()
    edge = geometry()[2] + 0.4   # just inside the ring between bezel and dial
    for y in range(H):
        for x in range(W):
            if math.hypot(x - W // 2, y - H // 2) <= edge:
                px[x, y] = tuple(255 - v for v in px[x, y])
    return out


def save_indexed(small, path):
    out = Image.new('P', (W, H))
    flat = []
    for col in PALETTE:
        flat += list(col)
    out.putpalette(flat + [0] * (768 - len(flat)))
    idx = {col: i for i, col in enumerate(PALETTE)}
    sp, op = small.load(), out.load()
    for y in range(H):
        for x in range(W):
            op[x, y] = idx[sp[x, y]]
    out.save(path, optimize=True, bits=2)


def mock(dial, hh, mm, ss, active, path):
    """Rough preview with hands, subdial readings drawn approximately."""
    R, band, r, off, sr = geometry()
    img = dial.convert('RGB').resize((W * 4, H * 4), Image.NEAREST)
    d = ImageDraw.Draw(img)
    K = 4
    cx = cy = W / 2 * K

    def pt(a, rad, c=(cx, cy)):
        return (c[0] + math.sin(a) * rad * K, c[1] - math.cos(a) * rad * K)

    def baton(a, length, wid, tail, col, lume):
        def poly(l, w, t):
            pts = [(-w, t), (w, t), (w, -l + w * 2), (0, -l), (-w, -l + w * 2)]
            return [(cx + (x * math.cos(a) - y * math.sin(a)) * K,
                     cy + (x * math.sin(a) + y * math.cos(a)) * K) for x, y in pts]
        d.polygon(poly(length, wid, tail), fill=col)
        d.polygon(poly(length - 3, wid - 1.2, -length * 0.25), fill=lume)

    f = ImageFont.truetype(F_SEMI, 13 * K)
    fl = ImageFont.truetype(F_BOLD, 9 * K)
    # Subdials: 9 = seconds, 3 = alerts, 6 = battery.
    lc, rc, bc = (cx - off * K, cy), (cx + off * K, cy), (cx, cy + off * K)
    for lbl, ang in (('60', 0), ('20', TAU / 3), ('40', 2 * TAU / 3)):
        x, y = pt(ang, sr - 9.5, lc)
        d.text((x, y), lbl, font=ImageFont.truetype(F_BOLD, 8 * K), fill=LGRAY, anchor='mm')
    if active:
        a = TAU * ss / 60
        d.line([pt(a + math.pi, 4, lc), pt(a, sr - 3, lc)], fill=WHITE, width=2 * K)
    d.ellipse([lc[0] - 2.5 * K, lc[1] - 2.5 * K, lc[0] + 2.5 * K, lc[1] + 2.5 * K], fill=WHITE)
    for sc, lab, val, frac in ((rc, 'ALERTS', '3', 0.3), (bc, 'BATT', '80%', 0.8)):
        d.text((sc[0], sc[1] - sr * 0.42 * K), lab, font=fl, fill=LGRAY, anchor='mm')
        d.text((sc[0], sc[1] + sr * 0.42 * K), val, font=f, fill=WHITE, anchor='mm')
        a = TAU * frac
        d.line([pt(a + math.pi, 4, sc), pt(a, sr - 3, sc)], fill=WHITE, width=2 * K)
        d.ellipse([sc[0] - 2.5 * K, sc[1] - 2.5 * K, sc[0] + 2.5 * K, sc[1] + 2.5 * K], fill=WHITE)

    ha = TAU * ((hh % 12) * 60 + mm) / 720
    ma = TAU * (mm * 60 + (ss if active else 0)) / 3600
    baton(ha, r * 0.58, 4.2, 12, LGRAY, WHITE)
    baton(ma, r * 0.92, 3.6, 12, LGRAY, WHITE)
    if active:
        sa = TAU * ss / 60
        d.line([pt(sa + math.pi, 24), pt(sa, r - 2)], fill=WHITE, width=int(1.5 * K))
    d.ellipse([cx - 5 * K, cy - 5 * K, cx + 5 * K, cy + 5 * K], fill=WHITE)
    d.ellipse([cx - 1.5 * K, cy - 1.5 * K, cx + 1.5 * K, cy + 1.5 * K], fill=DGRAY)
    img.resize((W * 2, H * 2), Image.LANCZOS).save(path)


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    small = quantize(render_hires())
    path = os.path.join(OUT, 'dial.png')
    save_indexed(small, path)
    print(path)
    light_path = os.path.join(OUT, 'dial-light.png')
    save_indexed(lighten(small), light_path)
    print(light_path)
    if len(sys.argv) > 2 and sys.argv[1] == '--preview':
        os.makedirs(sys.argv[2], exist_ok=True)
        mock(small, 10, 8, 0, False, os.path.join(sys.argv[2], 'mock-passive.png'))
        mock(small, 10, 8, 37, True, os.path.join(sys.argv[2], 'mock-active.png'))
        print('previews in', sys.argv[2])
