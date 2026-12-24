// The recipes: what to use and what to do when, for each method and roast.
// Plain C with nothing from the Pebble SDK, so tools/test_recipes.c can check it on any computer.
// Sources are listed in the README.
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { LIGHT, MEDIUM, DARK, ROASTS };
enum { M_V60, M_CHEMEX, M_AEROPRESS, M_FRENCH, M_CLEVER, M_ESPRESSO, M_MOKA, M_COLD, METHODS };
enum { STR_STANDARD, STR_STRONGER, STR_MILDER, STRENGTHS };

typedef enum { K_POUR, K_DO, K_WAIT } StepKind;   // pour water, do something with your hands, wait

#define BLOOM 101        // water for a step: twice the coffee's weight
#define TEMP_BOILED 0    // water straight from a boiled kettle
#define TEMP_ROOM (-1)
#define MAX_STEPS 9

typedef struct {
  const char *name, *note;
  int32_t secs[ROASTS];
  uint8_t water;         // what the scale reads when the step ends, in % of all the water; 0: no pouring
  uint8_t kind;
} Step;

typedef struct {
  const char *name, *about;
  const char *grind[ROASTS];
  int16_t ratio10[ROASTS];       // water per gram of coffee, times ten
  int16_t strength10;            // what "stronger" takes off the ratio and "milder" adds
  int16_t temp_c[ROASTS];
  int16_t dose, dose_min, dose_max, dose_step, water_max;   // grams
  uint8_t round_to;              // water is rounded to this many grams
  int16_t shot_from[ROASTS];     // espresso: the earliest good time to stop; 0 for the rest
  const char *done;
  uint8_t step_count;
  Step steps[MAX_STEPS];
} Method;

#define ALL(s) { s, s, s }

static const Method METHOD[METHODS] = {
  [M_V60] = {
    .name = "V60", .about = "Pour-over, bright and clean",
    .grind = { "Medium-fine", "Medium-fine", "Medium" },
    .ratio10 = { 170, 160, 150 }, .strength10 = 10, .temp_c = { 96, 94, 90 },
    .dose = 30, .dose_min = 12, .dose_max = 45, .dose_step = 1, .water_max = 750, .round_to = 5,
    .done = "Swirl and pour", .step_count = 5,
    .steps = {
      { "Bloom", "Wet it all, swirl", { 45, 45, 35 }, BLOOM, K_POUR },
      { "Pour", "Steady spiral", ALL(30), 60, K_POUR },
      { "Pour", "Slower, in the centre", ALL(30), 100, K_POUR },
      { "Stir, then swirl", "Once each way, then one gentle swirl", ALL(15), 0, K_DO },
      { "Drain", "Press Down when it runs dry", { 90, 80, 65 }, 0, K_WAIT },
    },
  },
  [M_CHEMEX] = {
    .name = "Chemex", .about = "Pour-over for sharing",
    .grind = { "Medium", "Medium-coarse", "Medium-coarse" },
    .ratio10 = { 160, 150, 145 }, .strength10 = 10, .temp_c = { 96, 94, 92 },
    .dose = 40, .dose_min = 20, .dose_max = 60, .dose_step = 1, .water_max = 900, .round_to = 5,
    .done = "Lift the filter out", .step_count = 9,
    .steps = {
      { "Bloom", "Slow spiral, wet it all", ALL(45), BLOOM, K_POUR },
      { "Pour", "Spiral outward", ALL(15), 50, K_POUR },
      { "Wait", "Let the level drop", ALL(20), 0, K_WAIT },
      { "Pour", "Spiral outward", ALL(10), 67, K_POUR },
      { "Wait", "Let the level drop", ALL(20), 0, K_WAIT },
      { "Pour", "Spiral outward", ALL(10), 83, K_POUR },
      { "Wait", "Let the level drop", ALL(20), 0, K_WAIT },
      { "Pour", "Last one", ALL(10), 100, K_POUR },
      { "Drain", "Press Down when it runs dry", { 150, 135, 120 }, 0, K_WAIT },
    },
  },
  [M_AEROPRESS] = {
    .name = "AeroPress", .about = "One quick, forgiving cup",
    .grind = { "Medium-fine", "Medium-fine", "Medium" },
    .ratio10 = { 180, 165, 150 }, .strength10 = 15, .temp_c = { 99, 92, 87 },
    .dose = 12, .dose_min = 8, .dose_max = 20, .dose_step = 1, .water_max = 240, .round_to = 5,
    .done = "Top up if you like", .step_count = 5,
    .steps = {
      { "Pour", "Wet all the coffee", ALL(10), 100, K_POUR },
      { "Steep", "Plunger in 1 cm to stop the drips", { 120, 120, 90 }, 0, K_WAIT },
      { "Swirl", "Hold both parts, swirl gently", ALL(10), 0, K_DO },
      { "Settle", "Let the grounds sink", ALL(30), 0, K_WAIT },
      { "Press", "Gently, all the way down", ALL(30), 0, K_DO },
    },
  },
  [M_FRENCH] = {
    .name = "French Press", .about = "Full and rich",
    .grind = { "Medium-coarse", "Coarse", "Coarse" },
    .ratio10 = { 150, 160, 170 }, .strength10 = 10, .temp_c = { 96, 94, 92 },
    .dose = 30, .dose_min = 12, .dose_max = 70, .dose_step = 1, .water_max = 1000, .round_to = 5,
    .done = "Pour it all out now", .step_count = 5,
    .steps = {
      { "Pour", "Soak all the grounds", ALL(30), 100, K_POUR },
      { "Steep", "Lid on, plunger up", { 255, 225, 210 }, 0, K_WAIT },
      { "Break the crust", "Stir the top, skim off the foam", ALL(20), 0, K_DO },
      { "Settle", "Leave it alone, less sludge", ALL(180), 0, K_WAIT },
      { "Press", "Slow and light", ALL(20), 0, K_DO },
    },
  },
  [M_CLEVER] = {
    .name = "Clever Dripper", .about = "Steep, then filter",
    .grind = { "Medium-fine", "Medium-fine", "Medium" },
    .ratio10 = { 170, 165, 160 }, .strength10 = 10, .temp_c = { 96, 94, 90 },
    .dose = 18, .dose_min = 12, .dose_max = 30, .dose_step = 1, .water_max = 480, .round_to = 5,
    .done = "Swirl and enjoy", .step_count = 6,
    .steps = {
      { "Pour water first", "Valve shut, no coffee yet", ALL(20), 100, K_POUR },
      { "Add the coffee", "Stir until it's all wet", ALL(15), 0, K_DO },
      { "Steep", "Lid on", { 120, 120, 100 }, 0, K_WAIT },
      { "Break the crust", "A quick stir", ALL(10), 0, K_DO },
      { "Settle", "Let the grounds sink", ALL(20), 0, K_WAIT },
      { "Drain", "Set it on your cup", ALL(60), 0, K_WAIT },
    },
  },
  [M_ESPRESSO] = {
    .name = "Espresso", .about = "Shot timer with a target",
    .grind = { "Extra fine", "Fine", "Fine, a bit coarser" },
    .ratio10 = { 24, 20, 18 }, .strength10 = 3, .temp_c = { 95, 93, 92 },
    .dose = 18, .dose_min = 7, .dose_max = 22, .dose_step = 1, .water_max = 80, .round_to = 1,
    .shot_from = { 28, 25, 22 },
    .done = "Enjoy", .step_count = 1,
    .steps = { { "Pull the shot", "", { 35, 30, 28 }, 0, K_WAIT } },
  },
  [M_MOKA] = {
    .name = "Moka Pot", .about = "Strong, from the stove",
    .grind = { "Medium-fine", "Medium-fine", "Medium-fine" },
    .ratio10 = { 80, 85, 90 }, .strength10 = 5, .temp_c = { TEMP_BOILED, TEMP_BOILED, TEMP_BOILED },
    .dose = 16, .dose_min = 6, .dose_max = 45, .dose_step = 1, .water_max = 420, .round_to = 5,
    .done = "Stir and pour", .step_count = 2,
    .steps = {
      { "On the heat", "Medium-low. Press Down at the first gurgle", { 285, 270, 240 }, 0, K_WAIT },
      { "Cool the base", "Off the heat, under the cold tap", ALL(15), 0, K_DO },
    },
  },
  [M_COLD] = {
    .name = "Cold Brew", .about = "Overnight concentrate",
    .grind = { "Coarse", "Coarse", "Extra coarse" },
    .ratio10 = { 80, 80, 80 }, .strength10 = 20, .temp_c = { TEMP_ROOM, TEMP_ROOM, TEMP_ROOM },
    .dose = 60, .dose_min = 20, .dose_max = 150, .dose_step = 5, .water_max = 1500, .round_to = 10,
    .done = "Strain it, then dilute", .step_count = 2,
    .steps = {
      { "Pour", "Stir until it's all wet", ALL(60), 100, K_POUR },
      { "Steep", "Covered, on the counter", { 18 * 3600, 16 * 3600, 12 * 3600 }, 0, K_WAIT },
    },
  },
};

static const char *const ROAST_NAME[ROASTS] = { "Light", "Medium", "Dark" };
static const char *const STRENGTH_NAME[STRENGTHS] = { "Standard", "Stronger", "Milder" };

typedef struct { uint8_t method, roast, strength; int16_t dose; } Brew;

static int round_to(int v, int to) { return (v + to / 2) / to * to; }

static int brew_ratio10(const Brew *b) {
  const Method *m = &METHOD[b->method];
  int r = m->ratio10[b->roast];
  return b->strength == STR_STRONGER ? r - m->strength10 : b->strength == STR_MILDER ? r + m->strength10 : r;
}

static int brew_water(const Brew *b) {
  return round_to((b->dose * brew_ratio10(b) + 5) / 10, METHOD[b->method].round_to);
}

// Keeps the coffee within what the brewer holds.
static void brew_clamp(Brew *b) {
  const Method *m = &METHOD[b->method];
  if (b->dose < m->dose_min) { b->dose = m->dose_min; }
  if (b->dose > m->dose_max) { b->dose = m->dose_max; }
  while (b->dose > m->dose_min && brew_water(b) > m->water_max) { b->dose -= m->dose_step; }
}

static int brew_step_secs(const Brew *b, int i) { return METHOD[b->method].steps[i].secs[b->roast]; }

// Seconds from the start of the brew to the start of step i. With i = step_count: the whole brew.
static int brew_step_start(const Brew *b, int i) {
  int s = 0;
  for (int k = 0; k < i; k++) { s += brew_step_secs(b, k); }
  return s;
}

static int brew_total(const Brew *b) { return brew_step_start(b, METHOD[b->method].step_count); }

// What the scale should read at the end of step i, or 0 when the step has no pouring.
static int brew_step_water(const Brew *b, int i) {
  const Method *m = &METHOD[b->method];
  int w = m->steps[i].water;
  if (!w) { return 0; }
  if (w == BLOOM) { return round_to(b->dose * 2, m->round_to); }
  if (w == 100) { return brew_water(b); }
  return round_to(brew_water(b) * w / 100, m->round_to);
}

// The step running `secs` into the brew; step_count when it's finished.
static int brew_step_at(const Brew *b, int secs) {
  int n = METHOD[b->method].step_count, end = 0;
  for (int i = 0; i < n; i++) {
    end += brew_step_secs(b, i);
    if (secs < end) { return i; }
  }
  return n;
}
