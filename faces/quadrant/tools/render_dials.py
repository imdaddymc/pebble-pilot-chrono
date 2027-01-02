#!/usr/bin/env python3
"""Pre-render the static dial of the Quadrant face, anti-aliased (Round 2 only).

Clean white dial with a thin grey rim, a fine X dividing it into four quadrants
(each with a small label along its line), and a faint inner ring around the
centre. Numbers, weather icon, hands and the accent marker are drawn by the C
code. No brand names or logos.

Geometry must match src/c/quadrant.c.
Usage: python3 tools/render_dials.py                 -> resources/images/dial.png and
                                                 dial-dark.png (dark mode)
       python3 tools/render_dials.py --preview DIR   -> also writes rough mock-ups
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
W = H = 260

WHITE = (255, 255, 255)
BLACK = (0, 0, 0)
LGRAY = (170, 170, 170)
DGRAY = (85, 85, 85)
ORANGE = (255, 85, 0)
PALETTE = [BLACK, DGRAY, LGRAY, WHITE]
PALETTE_DARK = PALETTE[::-1]   # dark mode is the same dial with the four greys swapped

R = W // 2
X_IN, X_OUT = 46, 116      # quadrant lines, radius range
INNER_RING = 40
LABEL_R = 90               # label centre along each line
LABEL_OFF = 6.5            # label offset from the line

# (line angle in degrees clockwise from 12, label, text rotation, side: -1 = toward 12)
QUADRANTS = [
    (315, 'DATE', -45, -1),
    (45, 'WEATHER', 45, -1),
    (225, 'ALERTS', 45, 1),
    (135, 'BATTERY', -45, 1),
]


class Canvas:
    def __init__(self):
        self.img = Image.new('RGB', (W * SS, H * SS), WHITE)
        self.d = ImageDraw.Draw(self.img)
        self.cx, self.cy = W / 2, H / 2

    def P(self, a, rad):
        return ((self.cx + math.sin(a) * rad) * SS, (self.cy - math.cos(a) * rad) * SS)

    def bar(self, a, r1, r2, col, width):
        p, q = self.P(a, r1), self.P(a, r2)
        dx, dy = q[0] - p[0], q[1] - p[1]
        ln = math.hypot(dx, dy) or 1
        nx, ny = -dy / ln * width * SS / 2, dx / ln * width * SS / 2
        self.d.polygon([(p[0] + nx, p[1] + ny), (q[0] + nx, q[1] + ny),
                        (q[0] - nx, q[1] - ny), (p[0] - nx, p[1] - ny)], fill=col)

    def disc(self, rad, col):
        self.d.ellipse([(self.cx - rad) * SS, (self.cy - rad) * SS,
                        (self.cx + rad) * SS, (self.cy + rad) * SS], fill=col)

    def ring(self, rad, col, width, inner=WHITE):
        self.disc(rad + width / 2, col)
        self.disc(rad - width / 2, inner)

    def rotated_text(self, s, font, x, y, rot, col, tracking=0.0):
        # Letter-spaced label, rotated rot degrees counter-clockwise about its centre.
        widths = [font.getlength(ch) for ch in s]
        total = sum(widths) + tracking * SS * (len(s) - 1)
        tile = Image.new('L', (int(total + font.size * 2), font.size * 3), 0)
        td = ImageDraw.Draw(tile)
        px = font.size
        for ch, w in zip(s, widths):
            td.text((px, tile.size[1] / 2), ch, font=font, fill=255, anchor='lm')
            px += w + tracking * SS
        tile = tile.rotate(rot, resample=Image.BICUBIC, expand=True)
        self.img.paste(Image.new('RGB', tile.size, col),
                       (int(x * SS - tile.size[0] / 2), int(y * SS - tile.size[1] / 2)), tile)


def render_hires():
    cv = Canvas()
    # Rim: a light grey band and a fine darker inner edge, like a polished case.
    cv.disc(R + 2, LGRAY)
    cv.disc(R - 3.2, DGRAY)
    cv.disc(R - 4.0, WHITE)

    cv.ring(INNER_RING, LGRAY, 1.1)

    lab = ImageFont.truetype(F_SEMI, int(8.5 * SS))
    for ang, text, rot, side in QUADRANTS:
        a = math.radians(ang)
        cv.bar(a, X_IN, X_OUT, LGRAY, 1.1)
        # Unit normal to the line on the requested side (toward 12 or 6).
        lx, ly = math.sin(a), -math.cos(a)
        nx, ny = -ly, lx
        if (ny < 0) != (side < 0):
            nx, ny = -nx, -ny
        x = cv.cx + lx * LABEL_R + nx * LABEL_OFF
        y = cv.cy + ly * LABEL_R + ny * LABEL_OFF
        cv.rotated_text(text, lab, x, y, rot, DGRAY, tracking=1.2)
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


def save_indexed(small, path, palette=PALETTE):
    out = Image.new('P', (W, H))
    flat = []
    for col in palette:
        flat += list(col)
    out.putpalette(flat + [0] * (768 - len(flat)))
    idx = {col: i for i, col in enumerate(PALETTE)}
    sp, op = small.load(), out.load()
    for y in range(H):
        for x in range(W):
            op[x, y] = idx[sp[x, y]]
    out.save(path, optimize=True, bits=2)


def mock(dial, hh, mm, ss, active, path):
    """Rough preview with readings and hands (positions match quadrant.c)."""
    K = 4
    img = dial.convert('RGB').resize((W * K, H * K), Image.NEAREST)
    d = ImageDraw.Draw(img)
    cx = cy = W / 2 * K
    big = ImageFont.truetype(F_SEMI, 40 * K)
    mid = ImageFont.truetype(F_SEMI, 34 * K)
    sm = ImageFont.truetype(F_SEMI, 20 * K)

    def t(s, f, x, y, col):
        d.text((x * K, y * K), s, font=f, fill=col, anchor='mm')

    d.polygon([((130 - 6) * K, 8 * K), ((130 + 6) * K, 8 * K), (130 * K, 17 * K)], fill=ORANGE)
    t('-3', mid, 126, 46, BLACK)
    d.ellipse([147 * K, 33 * K, 154 * K, 40 * K], outline=BLACK, width=int(1.6 * K))
    # cloud
    d.ellipse([120 * K, 74 * K, 132 * K, 86 * K], fill=DGRAY)
    d.ellipse([127 * K, 70 * K, 141 * K, 84 * K], fill=DGRAY)
    d.rectangle([121 * K, 80 * K, 140 * K, 86 * K], fill=DGRAY)
    t('17', big, 64, 116, BLACK)
    t('THU', sm, 64, 150, DGRAY)
    t('%d' % (hh % 12 or 12), big, 196, 116, BLACK)
    t('%02d' % mm, big, 196, 150, ORANGE)
    if active:
        t('%02d' % ss, sm, 234, 112, DGRAY)
    t('3', mid, 130, 196, ORANGE)
    t('80%', sm, 130, 228, DGRAY)

    def hand(a, length, tail, width, col):
        p = (cx - math.sin(a) * tail * K, cy + math.cos(a) * tail * K)
        q = (cx + math.sin(a) * length * K, cy - math.cos(a) * length * K)
        d.line([p, q], fill=WHITE, width=int((width + 2) * K))
        d.line([p, q], fill=col, width=int(width * K))

    ha = 2 * math.pi * ((hh % 12) * 60 + mm) / 720
    ma = 2 * math.pi * (mm * 60 + (ss if active else 0)) / 3600
    hand(ha, 62, 14, 9, BLACK)
    hand(ma, 100, 14, 7, BLACK)
    if active:
        sa = 2 * math.pi * ss / 60
        p = (cx - math.sin(sa) * 24 * K, cy + math.cos(sa) * 24 * K)
        q = (cx + math.sin(sa) * 118 * K, cy - math.cos(sa) * 118 * K)
        d.line([p, q], fill=ORANGE, width=2 * K)
    d.ellipse([cx - 7 * K, cy - 7 * K, cx + 7 * K, cy + 7 * K], fill=ORANGE)
    d.ellipse([cx - 2 * K, cy - 2 * K, cx + 2 * K, cy + 2 * K], fill=WHITE)
    img.resize((W * 2, H * 2), Image.LANCZOS).save(path)


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    small = quantize(render_hires())
    path = os.path.join(OUT, 'dial.png')
    save_indexed(small, path)
    print(path)
    dark_path = os.path.join(OUT, 'dial-dark.png')
    save_indexed(small, dark_path, PALETTE_DARK)
    print(dark_path)
    if len(sys.argv) > 2 and sys.argv[1] == '--preview':
        os.makedirs(sys.argv[2], exist_ok=True)
        mock(small, 10, 8, 0, False, os.path.join(sys.argv[2], 'mock-passive.png'))
        mock(small, 10, 8, 37, True, os.path.join(sys.argv[2], 'mock-active.png'))
        print('previews in', sys.argv[2])
