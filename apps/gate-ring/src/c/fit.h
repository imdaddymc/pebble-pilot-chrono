// Text that fits the round screen.
//
// Each line gets the width the circle has at its height, minus the column on the right where
// the button hints sit, so text never runs over the bezel, the ring or the hints. When a line
// is too long it is shortened step by step: common abbreviations (from the app's FIT_WORDS
// table), then street types dropped from an intersection ("Spadina Ave / King St W" becomes
// "Spadina / King"), then an alternative the caller offers, then the smaller font, and only
// then cut with "...".
//
// Include after W and C are defined. The app's own FIT_WORDS table (in order, ending in
// { NULL, NULL, 0 }) lives in fit_words.h.
#pragma once

#define HINTS_NONE   0
#define HINTS_ARROWS 1   // up and down triangles
#define HINTS_ALL    2   // the triangles and the select dot

typedef struct { const char *from, *to; uint8_t tail; } FitAbbr;   // tail: only at the end of a name

#include "fit_words.h"

static int fit_isqrt(int v) {
  int r = 0;
  while ((r + 1) * (r + 1) <= v) { r++; }
  return r;
}

static int fit_width(const char *t, GFont f) {
  return graphics_text_layout_get_content_size(t, f, GRect(0, 0, 1000, 80), GTextOverflowModeTrailingEllipsis,
                                               GTextAlignmentLeft).w;
}

// Half the width free for a line whose ink spans rows y0..y1 (screen coordinates): inside
// radius r, and clear of the hints (up/down at x 216-228 near y 72 and 188, select dot at
// x 234-242 on the centre line).
static int fit_half(int y0, int y1, int r, int hints) {
  int a = y0 - C, b = y1 - C;
  if (a < 0) { a = -a; }
  if (b < 0) { b = -b; }
  int dy = a > b ? a : b;
  int h = dy >= r ? 0 : fit_isqrt(r * r - dy * dy);
  if (hints) {
    if ((y0 < 84 && y1 > 60) || (y0 < 200 && y1 > 176)) { if (h > 210 - C) { h = 210 - C; } }
    if (hints == HINTS_ALL && y0 < 136 && y1 > 124) { if (h > 228 - C) { h = 228 - C; } }
  }
  return h;
}

static bool fit_word_char(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '\'';
}

// After a word: the end of the text or of one part of it (a "/", ".", ",", "-", ")" or a "·").
static bool fit_at_tail(const char *p) {
  while (*p == ' ') { p++; }
  return !*p || *p == '/' || *p == '.' || *p == ',' || *p == ')' || *p == '-' || (unsigned char)*p == 0xC2;
}

// Replaces whole-word `from` with the shorter `to`, in place. A `from` ending in a space
// ("Line " -> "L") may be followed by anything.
static bool fit_replace(char *s, const char *from, const char *to, bool tail) {
  size_t fl = strlen(from), tl = strlen(to);
  bool any = false;
  char *p = s;
  while ((p = strstr(p, from)) != NULL) {
    bool ok = (p == s || !fit_word_char(p[-1])) && (from[fl - 1] == ' ' || !fit_word_char(p[fl])) &&
              (!tail || fit_at_tail(p + fl));
    if (!ok) { p += fl; continue; }
    memcpy(p, to, tl);
    memmove(p + tl, p + fl, strlen(p + fl) + 1);
    p += tl;
    any = true;
  }
  return any;
}

static const char *FIT_SUFFIX[] = { "St", "Ave", "Rd", "Blvd", "Dr", "Cres", "Crt", "Pkwy", "Pl", "Ln", NULL };

static bool fit_is_suffix(const char *w, size_t n) {
  for (int i = 0; FIT_SUFFIX[i]; i++) {
    if (strlen(FIT_SUFFIX[i]) == n && strncmp(w, FIT_SUFFIX[i], n) == 0) { return true; }
  }
  return false;
}

static size_t fit_core(const char *w) {
  size_t n = strlen(w);
  while (n && (w[n - 1] == '.' || w[n - 1] == ',')) { n--; }
  return n;
}

// "Spadina Ave / King St W" -> "Spadina / King": street types (and a direction after one)
// dropped from the end of each street in an intersection.
static bool fit_squeeze(char *s, size_t cap) {
  if (!strstr(s, " / ")) { return false; }
  char in[96], out[96] = "";
  snprintf(in, sizeof(in), "%s", s);
  char *tok[24];
  int n = 0;
  char *p = in;
  while (*p && n < 24) {
    while (*p == ' ') { *p++ = 0; }
    if (!*p) { break; }
    tok[n++] = p;
    while (*p && *p != ' ') { p++; }
  }
  bool any = false;
  for (int i = 0; i < n; i++) {
    size_t core = fit_core(tok[i]);
    bool punct = core < strlen(tok[i]);
    bool after_word = i > 0 && strcmp(tok[i - 1], "/") != 0;
    if (after_word && fit_is_suffix(tok[i], core)) {
      const char *keep = tok[i] + core;
      int skip = 0;
      bool end = punct || i == n - 1 || strcmp(tok[i + 1], "/") == 0;
      if (!end) {
        size_t c2 = fit_core(tok[i + 1]);
        bool dir = c2 == 1 && strchr("NSEW", tok[i + 1][0]);
        if (dir && (c2 < strlen(tok[i + 1]) || i + 1 == n - 1 || strcmp(tok[i + 2], "/") == 0)) {
          end = true;
          skip = 1;
          keep = tok[i + 1] + c2;
        }
      }
      if (end) {
        strncat(out, keep, sizeof(out) - strlen(out) - 1);
        i += skip;
        any = true;
        continue;
      }
    }
    if (out[0]) { strncat(out, " ", sizeof(out) - strlen(out) - 1); }
    strncat(out, tok[i], sizeof(out) - strlen(out) - 1);
  }
  if (any) { snprintf(s, cap, "%s", out); }
  return any;
}

// Shortens t in place until it fits `room` pixels; returns the font to draw it in.
static GFont fit_shorten(char *t, size_t cap, GFont f, GFont small, const char *alt, int room) {
  if (fit_width(t, f) <= room) { return f; }
  for (const FitAbbr *a = FIT_WORDS; a->from; a++) {
    if (fit_replace(t, a->from, a->to, a->tail) && fit_width(t, f) <= room) { return f; }
  }
  if (fit_squeeze(t, cap) && fit_width(t, f) <= room) { return f; }
  if (alt && alt[0]) {
    snprintf(t, cap, "%s", alt);
    if (fit_width(t, f) <= room) { return f; }
  }
  return small ? small : f;   // anything still too long ends in "..."
}

static void fit_draw(GContext *ctx, const char *t, GFont f, GRect r, GTextAlignment a, GColor c) {
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, t, f, r, GTextOverflowModeTrailingEllipsis, a, NULL);
}

// One centred line at local y in a box h tall; oy is the layer's top on screen.
static void fit_center(GContext *ctx, const char *t, GFont f, GFont small, const char *alt, int y, int h, int oy,
                       int r, int hints, GColor c) {
  int half = fit_half(oy + y + h / 4, oy + y + h - h / 4, r, hints);   // the ink, not the whole box
  char buf[96];
  snprintf(buf, sizeof(buf), "%s", t);
  GFont use = fit_shorten(buf, sizeof(buf), f, small, alt, half * 2);
  fit_draw(ctx, buf, use, GRect(C - half, y + (use != f ? 3 : 0), half * 2, h), GTextAlignmentCenter, c);
}

// One left-aligned line starting at x, at most w wide and never past the circle or the hints.
static void fit_left(GContext *ctx, const char *t, GFont f, GFont small, const char *alt, int x, int y, int w, int h,
                     int oy, int r, int hints, GColor c) {
  int right = C + fit_half(oy + y + h / 4, oy + y + h - h / 4, r, hints);
  if (x + w > right) { w = right - x; }
  if (w < 0) { w = 0; }
  char buf[96];
  snprintf(buf, sizeof(buf), "%s", t);
  GFont use = fit_shorten(buf, sizeof(buf), f, small, alt, w);
  fit_draw(ctx, buf, use, GRect(x, y + (use != f ? 3 : 0), w, h), GTextAlignmentLeft, c);
}

// An alert in a box: two lines, split at the first ": ", ". ", " · " or " (" rather than inside
// a name, each line fitted to the box. Text with no such break wraps as usual.
static void fit_two(GContext *ctx, const char *msg, GFont f, GFont small, GRect box, GColor c) {
  char a[64], b[64];
  const char *cut = NULL;
  int skip = 0;
  const char *seps[] = { ": ", ". ", " \xc2\xb7 ", " (" };
  for (int i = 0; i < 4 && !cut; i++) {
    cut = strstr(msg, seps[i]);
    skip = i == 3 ? 1 : strlen(seps[i]);   // " (was E73)" keeps its bracket
  }
  int lh = box.size.h / 2;
  int room = box.size.w - 8;
  if (!cut || fit_width(msg, f) <= room) {
    snprintf(a, sizeof(a), "%s", msg);
    GFont use = fit_shorten(a, sizeof(a), f, small, NULL, room * 2);
    int th = graphics_text_layout_get_content_size(a, use, GRect(0, 0, room, box.size.h), GTextOverflowModeTrailingEllipsis,
                                                   GTextAlignmentCenter).h;
    int y = box.origin.y + (box.size.h - th) / 2 - 3;
    fit_draw(ctx, a, use, GRect(box.origin.x + 4, y, room, box.size.h), GTextAlignmentCenter, c);
    return;
  }
  size_t n = cut - msg;
  if (n >= sizeof(a)) { n = sizeof(a) - 1; }
  memcpy(a, msg, n);
  a[n] = 0;
  snprintf(b, sizeof(b), "%s", cut + skip);
  GFont fa = fit_shorten(a, sizeof(a), f, small, NULL, room);
  GFont fb = fit_shorten(b, sizeof(b), f, small, NULL, room);
  fit_draw(ctx, a, fa, GRect(box.origin.x + 4, box.origin.y - 2 + (fa != f ? 3 : 0), room, lh + 6), GTextAlignmentCenter, c);
  fit_draw(ctx, b, fb, GRect(box.origin.x + 4, box.origin.y + lh - 4 + (fb != f ? 3 : 0), room, lh + 6), GTextAlignmentCenter, c);
}
