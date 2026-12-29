// The parking sums, with nothing from the watch in them so tools/test_park.c can check them.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

#define MAX_MINS 1440
#define NO_LIMIT 0

// Time left, in four levels. Each has its own look and buzz.
enum { LV_FINE, LV_SOON, LV_NOW, LV_OVER };

static int park_level(int32_t left_s, int warn1_min, int warn2_min) {
  if (left_s <= 0) { return LV_OVER; }
  if (left_s <= warn2_min * 60) { return LV_NOW; }
  if (left_s <= warn1_min * 60) { return LV_SOON; }
  return LV_FINE;
}

// The next length up or down: every 5 min to half an hour, 15 to four hours, then 30.
static int park_step(int m, int dir) {
  int a = m < 0 ? -m : m;
  bool out = (m >= 0) == (dir > 0) || m == 0;   // moving away from zero
  int size = out ? (a < 30 ? 5 : a < 240 ? 15 : 30) : (a <= 30 ? 5 : a <= 240 ? 15 : 30);
  int r = a % size;
  int n = out ? a - r + size : r ? a - r : a - size;
  return m < 0 || (m == 0 && dir < 0) ? -n : n;
}

// When a change of `add` minutes would end. New time bought after running out starts now.
static int32_t park_extend(int32_t end, int32_t now, int add) {
  int32_t base = add > 0 && end < now ? now : end;
  return base + add * 60;
}

typedef struct { char num[8]; const char *unit; bool small; } Big;

// 45 -> "45" SEC, 2520 -> "42" MIN, 5100 -> "1:25" HRS, 45000 -> "12" HRS. Always rounded down,
// so the watch never promises time that isn't there.
static Big park_big(int32_t s, bool seconds) {
  Big b = { .unit = "MIN" };
  int m = s / 60;
  if (seconds && s < 60) { snprintf(b.num, sizeof(b.num), "%d", (int)(s < 0 ? 0 : s)); b.unit = "SEC"; }
  else if (m < 60) { snprintf(b.num, sizeof(b.num), "%d", m < 0 ? 0 : m); }
  else if (m < 600) { snprintf(b.num, sizeof(b.num), "%d:%02d", m / 60, m % 60); b.unit = "HRS"; b.small = true; }
  else if (m < 6000) { snprintf(b.num, sizeof(b.num), "%d", m / 60); b.unit = "HRS"; }
  else { int d = m / 1440; snprintf(b.num, sizeof(b.num), "%d", d > 99 ? 99 : d); b.unit = "DAYS"; }
  return b;
}

// Straight line to steps on the ground: a third further, at 80 m a minute.
static int park_walk_min(int32_t metres) {
  int m = (int)((metres * 4 / 3 + 79) / 80);
  return m < 1 ? 1 : m;
}

static void park_distance(char *num, size_t nn, const char **unit, int32_t m, bool feet) {
  if (feet) {
    int32_t ft = m * 3281 / 1000;
    if (ft < 1000) { snprintf(num, nn, "%d", (int)(ft < 20 ? ft : (ft + 5) / 10 * 10)); *unit = "ft"; return; }
    int32_t t = m * 10 / 1609;
    if (t < 1) { t = 1; }
    if (t < 100) { snprintf(num, nn, "%d.%d", (int)(t / 10), (int)(t % 10)); }
    else { snprintf(num, nn, "%d", (int)(t / 10)); }
    *unit = "mi";
    return;
  }
  if (m < 1000) { snprintf(num, nn, "%d", (int)(m < 100 ? m : m / 10 * 10)); *unit = "m"; }
  else if (m < 10000) { snprintf(num, nn, "%d.%d", (int)(m / 1000), (int)(m % 1000 / 100)); *unit = "km"; }
  else { snprintf(num, nn, "%d", (int)(m / 1000)); *unit = "km"; }
}

// Garage levels: 0 none, 1..5 = P5..P1, 6 = G, 7..15 = 1..9.
#define LEVELS 16
static void park_level_name(char *b, size_t n, int l) {
  if (l >= 1 && l <= 5) { snprintf(b, n, "P%d", 6 - l); }
  else if (l == 6) { snprintf(b, n, "G"); }
  else if (l >= 7 && l < LEVELS) { snprintf(b, n, "%d", l - 6); }
  else { snprintf(b, n, "-"); }
}

// A spot number: up to four letters or digits, set one place at a time. ' ' is an empty place, and
// ends the number. The first place starts with letters, the others with digits; both go round.
#define PLACES 4
static char park_place_step(int place, char c, int dir) {
  static const char *ORDER[2] = { " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ" };
  const char *o = ORDER[place > 0];
  int i = 0;
  while (o[i] && o[i] != c) { i++; }
  return o[((o[i] ? i : 0) + dir + 37) % 37];
}

// "P2 B142", "P2", "B142" or "". Returns false when there's nothing to show.
static bool park_place_text(char *b, size_t n, int level, const char *spot) {
  char l[8] = "";
  if (level) { park_level_name(l, sizeof(l), level); }
  snprintf(b, n, "%s%s%s", l, l[0] && spot[0] ? " " : "", spot);
  return b[0] != 0;
}
