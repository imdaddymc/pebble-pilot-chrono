// Checks every recipe at every dose, roast and strength. Run: gcc -I src/c tools/test_recipes.c -o /tmp/t && /tmp/t
#include <stdio.h>
#include <string.h>
#include "recipes.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
  for (int m = 0; m < METHODS; m++) {
    const Method *me = &METHOD[m];
    CHECK(me->step_count >= 1 && me->step_count <= MAX_STEPS, "%s step count", me->name);
    for (int r = 0; r < ROASTS; r++) {
      Brew d = { m, r, STR_STANDARD, me->dose };
      brew_clamp(&d);
      CHECK(d.dose == me->dose, "%s default dose doesn't fit the brewer", me->name);
      printf("%-15s %-6s %3dg + %4dg  1:%d.%d  %3dC  %-19s", me->name, ROAST_NAME[r], d.dose, brew_water(&d),
             brew_ratio10(&d) / 10, brew_ratio10(&d) % 10, me->temp_c[r], me->grind[r]);
      for (int i = 0; i < me->step_count; i++) {
        int s = brew_step_start(&d, i);
        printf(" | %d:%02d %s", s / 60, s % 60, me->steps[i].name);
        if (brew_step_water(&d, i)) { printf(" %dg", brew_step_water(&d, i)); }
      }
      int t = brew_total(&d);
      printf(" | %d:%02d end\n", t / 60, t % 60);
      if (r) { CHECK(me->temp_c[r] <= me->temp_c[r - 1], "%s: darker roast is hotter", me->name); }
      for (int st = 0; st < STRENGTHS; st++) {
        for (int dose = me->dose_min; dose <= me->dose_max; dose += me->dose_step) {
          Brew b = { m, r, st, dose };
          brew_clamp(&b);
          CHECK(brew_water(&b) <= me->water_max, "%s overflows at %dg", me->name, dose);
          CHECK(b.dose >= me->dose_min, "%s clamps below its smallest dose", me->name);
          int prev = 0, pours = 0;
          for (int i = 0; i < me->step_count; i++) {
            CHECK(brew_step_secs(&b, i) > 0, "%s step %d has no time", me->name, i);
            CHECK(brew_step_at(&b, brew_step_start(&b, i)) == i, "%s step %d start", me->name, i);
            CHECK(brew_step_at(&b, brew_step_start(&b, i + 1) - 1) == i, "%s step %d end", me->name, i);
            int w = brew_step_water(&b, i);
            CHECK((w > 0) == (me->steps[i].kind == K_POUR), "%s step %d: water and kind disagree", me->name, i);
            if (w) { CHECK(w > prev, "%s step %d pours nothing at %dg", me->name, i, dose); prev = w; pours++; }
          }
          if (pours) { CHECK(prev == brew_water(&b), "%s ends at %d of %d", me->name, prev, brew_water(&b)); }
          CHECK(brew_step_at(&b, brew_total(&b)) == me->step_count, "%s end", me->name);
        }
      }
      Brew s = d, w = d;
      s.strength = STR_STRONGER; w.strength = STR_MILDER;
      CHECK(brew_water(&s) < brew_water(&d) && brew_water(&w) > brew_water(&d), "%s strengths", me->name);
    }
  }
  printf("%d checks, %d failed\n", checks, fails);
  return fails != 0;
}
