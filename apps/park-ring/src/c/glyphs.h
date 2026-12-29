// Made by tools/render_digits.py. Where each character sits in the digit sheets.
#pragma once

#define GLYPHS "0123456789:PG-"
typedef struct { int16_t x, w; } Glyph;
#define BIG_H 110
static const Glyph BIG[] = { { 0, 77 }, { 84, 48 }, { 136, 75 }, { 216, 73 }, { 296, 82 }, { 384, 73 }, { 464, 73 }, { 544, 68 }, { 616, 74 }, { 696, 72 }, { 772, 48 }, { 824, 80 }, { 908, 81 }, { 996, 56 } };
#define MID_H 80
static const Glyph MID[] = { { 0, 55 }, { 60, 34 }, { 100, 54 }, { 160, 53 }, { 220, 59 }, { 284, 53 }, { 344, 53 }, { 404, 49 }, { 460, 53 }, { 520, 52 }, { 576, 34 }, { 616, 57 }, { 680, 58 }, { 744, 40 } };
