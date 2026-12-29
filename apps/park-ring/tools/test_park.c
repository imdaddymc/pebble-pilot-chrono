// gcc -Wall -I src/c tools/test_park.c -o /tmp/t && /tmp/t
#include <string.h>
#include "park.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static void big(int s, bool sec, const char *num, const char *unit) {
  Big b = park_big(s, sec);
  CHECK(!strcmp(b.num, num) && !strcmp(b.unit, unit), "%d s shows %s %s, not %s %s", s, b.num, b.unit, num, unit);
}
static void dist(int m, bool ft, const char *num, const char *unit) {
  char n[8]; const char *u;
  park_distance(n, sizeof(n), &u, m, ft);
  CHECK(!strcmp(n, num) && !strcmp(u, unit), "%d m shows %s %s, not %s %s", m, n, u, num, unit);
}

int main(void) {
  // Up then down comes back to the same place, all the way to the top.
  int m = 0, n = 0;
  while (m < MAX_MINS) {
    int up = park_step(m, 1);
    CHECK(up > m, "step up from %d gives %d", m, up);
    CHECK(park_step(up, -1) == m, "down from %d gives %d, not %d", up, park_step(up, -1), m);
    CHECK(park_step(-m, -1) == -up, "mirror of %d", m);
    CHECK(park_step(-up, 1) == -m, "mirror back of %d", up);
    m = up; n++;
  }
  CHECK(m == MAX_MINS, "steps end at %d", m);
  printf("%d presses from no limit to 24 h\n", n);
  CHECK(park_step(20, 1) == 25 && park_step(30, 1) == 45 && park_step(240, 1) == 270, "step sizes");

  CHECK(park_level(901, 15, 5) == LV_FINE, "15:01"); CHECK(park_level(900, 15, 5) == LV_SOON, "15:00");
  CHECK(park_level(300, 15, 5) == LV_NOW, "5:00");   CHECK(park_level(1, 15, 5) == LV_NOW, "0:01");
  CHECK(park_level(0, 15, 5) == LV_OVER, "0:00");    CHECK(park_level(60, 15, 0) == LV_SOON, "second warning off");
  CHECK(park_level(60, 0, 0) == LV_FINE, "both off"); CHECK(park_level(-1, 0, 0) == LV_OVER, "over with both off");

  CHECK(park_extend(1000, 500, 30) == 2800, "extend early");
  CHECK(park_extend(1000, 5000, 30) == 6800, "extend after running out");
  CHECK(park_extend(9000, 5000, -30) == 7200, "take time off");

  big(59, true, "59", "SEC"); big(60, true, "1", "MIN"); big(59, false, "0", "MIN"); big(3599, true, "59", "MIN");
  big(3600, true, "1:00", "HRS"); big(35999, true, "9:59", "HRS"); big(36000, true, "10", "HRS");
  big(86400, true, "24", "HRS"); big(400000, false, "4", "DAYS"); big(-5, true, "0", "SEC");
  dist(7, false, "7", "m"); dist(247, false, "240", "m"); dist(1250, false, "1.2", "km"); dist(12800, false, "12", "km");
  dist(3, true, "9", "ft"); dist(100, true, "330", "ft"); dist(1609, true, "1.0", "mi"); dist(400, true, "0.2", "mi");
  CHECK(park_walk_min(0) == 1 && park_walk_min(600) == 10, "walk %d", park_walk_min(600));
  char b[8];
  const char *names[] = { "-", "P5", "P4", "P3", "P2", "P1", "G", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
  for (int i = 0; i < LEVELS; i++) { park_level_name(b, sizeof(b), i); CHECK(!strcmp(b, names[i]), "level %d is %s", i, b); }
  for (int p = 0; p < PLACES; p++) {
    char c = ' ';
    for (int i = 0; i < 37; i++) {
      char u = park_place_step(p, c, 1);
      CHECK(park_place_step(p, u, -1) == c, "place %d '%c' back", p, u);
      CHECK(i == 36 || u != ' ', "place %d comes round early", p);
      c = u;
    }
    CHECK(c == ' ', "place %d goes round", p);
  }
  CHECK(park_place_step(0, ' ', 1) == 'A' && park_place_step(1, ' ', 1) == '0' && park_place_step(1, '?', 1) == '0', "first characters");
  char t[16];
  CHECK(park_place_text(t, sizeof(t), 4, "B142") && !strcmp(t, "P2 B142"), "both: %s", t);
  CHECK(park_place_text(t, sizeof(t), 0, "B142") && !strcmp(t, "B142"), "spot only: %s", t);
  CHECK(park_place_text(t, sizeof(t), 6, "") && !strcmp(t, "G"), "level only: %s", t);
  CHECK(!park_place_text(t, sizeof(t), 0, "") && !t[0], "neither");
  printf("%d checks, %d failed\n", checks, fails);
  return fails != 0;
}
