#!/usr/bin/env python3
"""Draws the very large digits (too big for a Pebble font) as 4-shade sheets, plus src/c/glyphs.h.
The app recolours the four shades, so one sheet serves every background. Needs Pillow."""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
FONT = os.path.join(ROOT, 'resources/fonts/BarlowSemiCondensed-Bold.ttf')
CHARS = '0123456789:PG-'
SPOT = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ'   # a parking spot's number
SS = 4


def sheet(name, cap, chars=CHARS):
    size = 10
    while True:   # the size whose digits are `cap` pixels tall
        f = ImageFont.truetype(FONT, size * SS)
        b = f.getbbox('0', anchor='ls')
        if (b[3] - b[1]) >= cap * SS:
            break
        size += 1
    drop = max(f.getbbox(c, anchor='ls')[3] for c in chars)
    rise = -min(f.getbbox(c, anchor='ls')[1] for c in chars)
    h = (rise + drop) // SS + 2
    cells, x = [], 0
    for c in chars:
        adv = round(f.getlength(c) / SS)
        cells.append((x, adv))
        x += (adv + 3) // 4 * 4 + 4
    img = Image.new('L', (x * SS, h * SS), 0)
    d = ImageDraw.Draw(img)
    for c, (cx, _) in zip(chars, cells):
        d.text((cx * SS, rise + SS), c, font=f, fill=255, anchor='ls')
    img = img.resize((x, h), Image.LANCZOS).point(lambda v: min(3, (v + 42) // 85) * 85)
    pal = Image.new('P', img.size)
    pal.putpalette([v for s in (0, 85, 170, 255) for v in (s, s, s)])
    pal.putdata([v // 85 for v in img.tobytes()])
    pal.save(os.path.join(ROOT, f'resources/images/{name}.png'), bits=2)
    print(name, 'font', size, 'sheet', img.size, dict(zip(chars, (a for _, a in cells))))
    return h, cells


def icon():
    s = 25 * 8
    im = Image.new('L', (s, s), 0)
    d = ImageDraw.Draw(im)
    d.ellipse((4, 4, s - 5, s - 5), fill=255)
    d.text((s / 2, s / 2), 'P', font=ImageFont.truetype(FONT, 150), fill=0, anchor='mm')
    a = im.resize((25, 25), Image.LANCZOS)
    out = Image.new('RGBA', (25, 25), (0, 0, 0, 0))
    out.putalpha(a.point(lambda v: min(3, (v + 42) // 85) * 85))
    out.save(os.path.join(ROOT, 'resources/images/menu_icon.png'))


with open(os.path.join(ROOT, 'src/c/glyphs.h'), 'w') as o:
    o.write('// Made by tools/render_digits.py. Where each character sits in the digit sheets.\n#pragma once\n\n')
    o.write(f'#define GLYPHS "{CHARS}"\n')
    o.write('typedef struct { int16_t x, w; } Glyph;\n')
    o.write(f'#define SPOT_GLYPHS "{SPOT}"\n')
    for name, cap, chars in (('big', 108, CHARS), ('mid', 78, CHARS), ('spot', 44, SPOT)):
        h, cells = sheet(name, cap, chars)
        o.write(f'#define {name.upper()}_H {h}\n')
        o.write(f'static const Glyph {name.upper()}[] = {{ ' + ', '.join(f'{{ {x}, {w} }}' for x, w in cells) + ' };\n')
icon()
