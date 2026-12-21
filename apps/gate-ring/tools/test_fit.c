// Host test for src/c/fit.h: the abbreviation and intersection steps, with a fake font where
// every character is 7 px wide. Run from the app folder: gcc -I src/c tools/test_fit.c -o /tmp/test_fit && /tmp/test_fit
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>

typedef int GFont;
typedef struct { int16_t x, y; } GPoint;
typedef struct { int16_t w, h; } GSize;
typedef struct { GPoint origin; GSize size; } GRect;
typedef int GContext;
typedef int GColor;
typedef int GTextAlignment;
typedef int GTextOverflowMode;
#define GRect(x, y, w, h) ((GRect){ { (x), (y) }, { (w), (h) } })
#define GTextOverflowModeTrailingEllipsis 0
#define GTextAlignmentLeft 0
#define GTextAlignmentCenter 1
static GSize graphics_text_layout_get_content_size(const char *t, GFont f, GRect r, GTextOverflowMode m, GTextAlignment a) {
  return (GSize){ (int16_t)(strlen(t) * f), (int16_t)(f * 3) };
}
static char s_last[128];
static void graphics_context_set_text_color(GContext *c, GColor k) {}
static void graphics_draw_text(GContext *c, const char *t, GFont f, GRect r, GTextOverflowMode m, GTextAlignment a, void *x) {
  snprintf(s_last, sizeof(s_last), "%s", t);
}

#define W 260
#define C 130
#include "fit.h"

static int fails;
static void expect(const char *in, int room, const char *want) {
  char buf[96];
  snprintf(buf, sizeof(buf), "%s", in);
  fit_shorten(buf, sizeof(buf), 7, 0, NULL, room);
  bool ok = strcmp(buf, want) == 0;
  if (!ok) { fails++; }
  printf("%s  %-34s -> %s%s%s\n", ok ? "ok  " : "FAIL", in, buf, ok ? "" : "   wanted ", ok ? "" : want);
}
static void two(const char *msg, const char *a, const char *b) {
  // fit_two draws two lines; check where it splits.
  const char *cut = strstr(msg, ": ");
  if (!cut) { cut = strstr(msg, ". "); }
  int skip = 2;
  if (!cut) { cut = strstr(msg, " ("); skip = 1; }
  char x[64] = "", y[64] = "";
  if (cut) { snprintf(x, sizeof(x), "%.*s", (int)(cut - msg), msg); snprintf(y, sizeof(y), "%s", cut + skip); }
  bool ok = !strcmp(x, a) && !strcmp(y, b);
  if (!ok) { fails++; }
  printf("%s  split %-28s -> [%s] [%s]\n", ok ? "ok  " : "FAIL", msg, x, y);
}

int main(void) {
  expect("05:59 Fort Lauderdale", 120, "05:59 Ft Lauderdale");
  expect("to Sault Sainte Marie YAM", 150, "to Sault Ste Marie YAM");
  expect("T1 International", 100, "T1 Intl");
  expect("Delayed 35 min", 80, "Dly 35 min");
  two("AC 856: Gate now E75 (was E73)", "AC 856", "Gate now E75 (was E73)");
  two("Gate now E75 (was E73)", "Gate now E75", "(was E73)");
  char buf[64] = "06:15 Fort Lauderdale";
  fit_shorten(buf, sizeof(buf), 7, 0, "06:15 FLL", 100);
  if (strcmp(buf, "06:15 FLL")) { fails++; printf("FAIL code fallback: %s\n", buf); } else { puts("ok    code fallback -> 06:15 FLL"); }
  puts(fails ? "FAILED" : "All passed");
  return fails ? 1 : 0;
}
