// Brew Ring: a coffee timer for Pebble Round 2.
// Pick a method and a roast; the recipe card gives the coffee, water, ratio, temperature and grind,
// and the timer walks through every pour and wait with a buzz at each step.
//
// Lists: Up/Down scroll, Select opens.
// Recipe: Up/Down change the coffee, Select starts, hold Select for stronger or milder.
// Timer: Select pauses, Down skips to the next step, Up goes back a step, hold Select stops the brew.
// Back leaves a brew running. If the app is closed, the watch opens it again for the next step.

#include <pebble.h>
#include "recipes.h"

#define W 260
#define C 130
#define PERSIST_SETTINGS 1
#define PERSIST_PREFS 2
#define PERSIST_RUNS 3
#define READY_MS 3000          // "get ready" before the first pour
#define SHOT_LIMIT_MS 90000    // a forgotten espresso shot stops here
#define KEEP_DONE_S 1800       // a finished brew stays on the first screen this long
#define KEEP_COLD_S 43200

#ifndef DEFAULT_THEME_MODE
#define DEFAULT_THEME_MODE THEME_DARK
#endif
#include "theme.h"

#define BG     (s_dark ? GColorBlack : GColorWhite)
#define INK    (s_dark ? GColorWhite : GColorBlack)
#define MUTED  (s_dark ? GColorLightGray : GColorDarkGray)
#define FAINT  (s_dark ? GColorDarkGray : GColorLightGray)
#define ACCENT (s_dark ? GColorChromeYellow : GColorWindsorTan)
#define WATER  (s_dark ? GColorPictonBlue : GColorCobaltBlue)
#define GOOD   (s_dark ? GColorMediumSpringGreen : GColorIslamicGreen)
#define BAND   GColorWindsorTan   // white text goes on this in both modes

#include "fit.h"

// Settings from the phone. Saved as is, so only add at the end.
static struct { uint8_t temp_f, heads_up; } s_set = { 0, 1 };

// What was used last for each method.
typedef struct { uint8_t roast, strength; int16_t dose; } Pref;
static struct { uint8_t last_method; Pref p[METHODS]; } s_prefs;

// A brew in progress. Its position on the recipe's timeline is now - t0, so it stays right while
// the app is closed. Skipping or pausing moves t0.
typedef struct {
  uint8_t active, paused, done;
  Brew b;
  int32_t t0_s;
  int16_t t0_ms;
  int32_t pos_ms;      // where it stands while paused or done
  int32_t skipped_ms;  // time jumped over (or, if negative, repeated)
  int32_t ended_s;     // when it finished
} Run;

// Cold brew has its own place, so a V60 in the morning doesn't end last night's steep.
enum { SLOT_HOT, SLOT_COLD, SLOTS };
static Run s_run[SLOTS];
static int s_step[SLOTS] = { -2, -2 };   // the step last buzzed for
static bool s_warned[SLOTS];
static int s_show;                       // the slot on the timer screen
static Brew s_brew;                      // the recipe card
static bool s_replace_asked;
static AppTimer *s_timer;

static GFont s_big, s_num, s_g14, s_g14b, s_g18, s_g18b, s_g24b;

static Window *s_recipe_win, *s_timer_win;
static Layer *s_recipe_layer, *s_timer_layer;

static int slot_of(int method) { return method == M_COLD ? SLOT_COLD : SLOT_HOT; }
static bool is_shot(const Brew *b) { return METHOD[b->method].shot_from[b->roast] > 0; }

// ---------------------------------------------------------------- shared drawing

static void text(GContext *ctx, const char *t, GFont f, GRect r, GTextAlignment a, GColor c) {
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, t, f, r, GTextOverflowModeTrailingEllipsis, a, NULL);
}

static void fill(GContext *ctx, GRect b, GColor c) {
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
}

static void triangle(GContext *ctx, GPoint p, bool up, GColor c) {
  GPoint pts[3] = {
    { p.x - 6, p.y + (up ? 4 : -4) }, { p.x + 6, p.y + (up ? 4 : -4) }, { p.x, p.y + (up ? -5 : 5) }
  };
  GPathInfo info = { .num_points = 3, .points = pts };
  GPath *path = gpath_create(&info);
  graphics_context_set_fill_color(ctx, c);
  gpath_draw_filled(ctx, path);
  gpath_destroy(path);
}

// Play: a triangle pointing right.
static void play_icon(GContext *ctx, GPoint p, GColor c) {
  GPoint pts[3] = { { p.x - 5, p.y - 7 }, { p.x - 5, p.y + 7 }, { p.x + 6, p.y } };
  GPathInfo info = { .num_points = 3, .points = pts };
  GPath *path = gpath_create(&info);
  graphics_context_set_fill_color(ctx, c);
  gpath_draw_filled(ctx, path);
  gpath_destroy(path);
}

#define HINT_UP   GPoint(222, 72)
#define HINT_SEL  GPoint(238, C)
#define HINT_DOWN GPoint(222, 188)

static void fmt_clock(char *buf, size_t n, int secs) {
  if (secs >= 3600) { snprintf(buf, n, "%d:%02d:%02d", secs / 3600, secs / 60 % 60, secs % 60); }
  else { snprintf(buf, n, "%d:%02d", secs / 60, secs % 60); }
}

// "3:30" or, for long steeps, "16 h".
static void fmt_long(char *buf, size_t n, int secs) {
  if (secs < 3600) { fmt_clock(buf, n, secs); }
  else if (secs / 60 % 60 < 2) { snprintf(buf, n, "%d h", secs / 3600); }
  else { snprintf(buf, n, "%d h %d min", secs / 3600, secs / 60 % 60); }
}

static void fmt_temp(char *buf, size_t n, int c) {
  if (c == TEMP_BOILED) { snprintf(buf, n, "Just boiled"); }
  else if (c == TEMP_ROOM) { snprintf(buf, n, "Room temp"); }
  else if (s_set.temp_f) { snprintf(buf, n, "%d\xc2\xb0""F", (c * 9 + 2) / 5 + 32); }
  else { snprintf(buf, n, "%d\xc2\xb0""C", c); }
}

static void fmt_ratio(char *buf, size_t n, int r10) {
  if (r10 % 10) { snprintf(buf, n, "1:%d.%d", r10 / 10, r10 % 10); }
  else { snprintf(buf, n, "1:%d", r10 / 10); }
}

// ---------------------------------------------------------------- the brew clock

static int32_t run_pos_ms(const Run *r) {
  if (r->paused || r->done) { return r->pos_ms; }
  time_t s;
  uint16_t ms = time_ms(&s, NULL);
  int32_t d = (int32_t)s - r->t0_s;
  if (d > 1000000) { d = 1000000; }        // days late: long finished, and it still fits in ms
  if (d < -10) { d = -10; }
  return d * 1000 + (int32_t)ms - r->t0_ms;
}

static void run_set_pos(Run *r, int32_t pos) {
  time_t s;
  uint16_t ms = time_ms(&s, NULL);
  int32_t t = (int32_t)ms - pos % 1000;
  r->t0_s = (int32_t)s - pos / 1000;
  while (t < 0) { t += 1000; r->t0_s--; }
  while (t >= 1000) { t -= 1000; r->t0_s++; }
  r->t0_ms = t;
  r->pos_ms = pos;
}

// The current step, -1 while getting ready, step_count when finished.
static int run_step(const Run *r) {
  int32_t pos = run_pos_ms(r);
  if (r->done) { return METHOD[r->b.method].step_count; }
  if (pos < 0) { return -1; }
  if (is_shot(&r->b)) { return 0; }
  return brew_step_at(&r->b, pos / 1000);
}

static void save_runs(void) { persist_write_data(PERSIST_RUNS, s_run, sizeof(s_run)); }

static void buzz(int kind) {
#ifndef DEMO
  static const uint32_t POUR[] = { 600 };
  static const uint32_t DO[] = { 200, 120, 200 };
  static const uint32_t DONE[] = { 400, 150, 400, 150, 700 };
  switch (kind) {
    case K_POUR: vibes_enqueue_custom_pattern((VibePattern){ .durations = POUR, .num_segments = 1 }); break;
    case K_DO:   vibes_enqueue_custom_pattern((VibePattern){ .durations = DO, .num_segments = 3 }); break;
    case K_WAIT: vibes_short_pulse(); break;
    default:     vibes_enqueue_custom_pattern((VibePattern){ .durations = DONE, .num_segments = 5 }); break;
  }
  light_enable_interaction();
#endif
}

static void run_finish(int slot, int32_t pos, int32_t ended_s) {
  Run *r = &s_run[slot];
  r->pos_ms = pos;
  r->done = 1;
  r->paused = 0;
  r->ended_s = ended_s;
  save_runs();
}

static void dirty(void);

// Buzzes for steps that have begun since the last look and finishes brews that ran out.
static void run_check(int slot) {
  Run *r = &s_run[slot];
  if (!r->active || r->done || r->paused) { return; }
  int32_t pos = run_pos_ms(r);
  if (is_shot(&r->b)) {
    int from = METHOD[r->b.method].shot_from[r->b.roast], to = brew_total(&r->b);
    int zone = pos < from * 1000 ? 0 : pos < to * 1000 ? 1 : 2;
    if (zone != s_step[slot]) {
      if (s_step[slot] >= 0 && zone > 0) { buzz(zone == 1 ? K_POUR : K_DO); }
      s_step[slot] = zone;
    }
    if (pos >= SHOT_LIMIT_MS) { run_finish(slot, SHOT_LIMIT_MS, time(NULL)); }
    return;
  }
  int n = METHOD[r->b.method].step_count, step = run_step(r);
  if (step != s_step[slot]) {
    s_warned[slot] = false;
    s_step[slot] = step;
    if (step >= n) {
      int total = brew_total(&r->b) * 1000;
      buzz(-1);
      run_finish(slot, total, (int32_t)time(NULL) - (pos - total) / 1000);
    } else if (step >= 0) { buzz(METHOD[r->b.method].steps[step].kind); }
  } else if (step >= 0 && !s_warned[slot]) {
    int32_t left = brew_step_start(&r->b, step + 1) * 1000 - pos;
    if (left <= 3000 && brew_step_secs(&r->b, step) >= 15) {
      s_warned[slot] = true;
      if (s_set.heads_up) {
#ifndef DEMO
        static const uint32_t TICK[] = { 60 };
        vibes_enqueue_custom_pattern((VibePattern){ .durations = TICK, .num_segments = 1 });
#endif
      }
    }
  }
}

// Looks at the brews at every whole second while one is running.
static void run_schedule(void);
static void run_timer(void *data) {
  s_timer = NULL;
  for (int i = 0; i < SLOTS; i++) { run_check(i); }
  dirty();
  run_schedule();
}

static void run_schedule(void) {
  if (s_timer) { app_timer_cancel(s_timer); s_timer = NULL; }
#ifndef DEMO
  int32_t wait = 0;
  for (int i = 0; i < SLOTS; i++) {
    Run *r = &s_run[i];
    if (!r->active || r->done || r->paused) { continue; }
    int32_t pos = run_pos_ms(r), w = 1000 - ((pos % 1000) + 1000) % 1000 + 5;
    if (!wait || w < wait) { wait = w; }
  }
  if (wait) { s_timer = app_timer_register(wait, run_timer, NULL); }
#endif
}

static void run_start(const Brew *b) {
  int slot = slot_of(b->method);
  Run *r = &s_run[slot];
  memset(r, 0, sizeof(*r));
  r->active = 1;
  r->b = *b;
  run_set_pos(r, is_shot(b) ? 0 : -READY_MS);
  s_step[slot] = is_shot(b) ? 0 : -1;
  s_warned[slot] = false;
  s_show = slot;
  save_runs();
  run_schedule();
}

static void run_clear(int slot) {
  memset(&s_run[slot], 0, sizeof(Run));
  s_step[slot] = -2;
  save_runs();
  run_schedule();
}

static void run_pause(Run *r) {
  if (r->paused) {
    r->paused = 0;
    run_set_pos(r, r->pos_ms);
  } else {
    r->pos_ms = run_pos_ms(r);
    r->paused = 1;
  }
  save_runs();
  run_schedule();
}

static void run_jump(int slot, int step) {
  Run *r = &s_run[slot];
  int32_t from = run_pos_ms(r), to = brew_step_start(&r->b, step) * 1000;
  if (from >= 0) { r->skipped_ms += to - from; }
  run_set_pos(r, to);
  if (r->paused) { r->pos_ms = to; }
  s_step[slot] = -2;      // buzz for the step it lands on
  run_check(slot);
  save_runs();
  run_schedule();
}

// Has the watch open the app again at each brew's next step. Once open it keeps time itself, so one
// wake-up per brew is enough.
static void schedule_wakeups(void) {
  wakeup_cancel_all();
  int32_t now = time(NULL);
  for (int s = 0; s < SLOTS; s++) {
    Run *r = &s_run[s];
    if (!r->active || r->done || r->paused || is_shot(&r->b)) { continue; }
    int n = METHOD[r->b.method].step_count;
    for (int i = 0; i <= n; i++) {
      int32_t at = r->t0_s + brew_step_start(&r->b, i) + (r->t0_ms > 0);
      if (at <= now + 2) { continue; }
      // The system keeps wake-ups a minute apart, other apps' included, so a taken moment moves later.
      for (int late = 0; late <= 120; late += 20) {
        if (wakeup_schedule(at + late, s, true) >= 0) { break; }
      }
      break;
    }
  }
}

// ---------------------------------------------------------------- round list (methods, roasts)

#define ROW_PITCH 46
#define BAND_Y 100
#define BAND_H 60
#define ROWS_Y 62
#define ROWS_H 136

typedef struct { char title[40]; char sub[49]; } Row;

typedef struct {
  Window *win;
  Layer *base, *rows, *band, *top;
  int sel;
  int (*count)(void);
  void (*row)(int i, Row *r);
  void (*head)(char *eyebrow, size_t en, char *title, size_t tn);
  void (*select)(int i);
} List;

static List s_home, s_roasts;

static List *list_of(Layer *layer) { return *(List **)layer_get_data(layer); }

static void list_base_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  fill(ctx, layer_get_bounds(layer), BG);
  char eyebrow[48], title[48];
  l->head(eyebrow, sizeof(eyebrow), title, sizeof(title));
  fit_center(ctx, eyebrow, s_g14b, NULL, NULL, 14, 18, 0, 118, HINTS_NONE, ACCENT);
  // The title gives way to the rows once there is one above the band.
  if (l->sel == 0) { fit_center(ctx, title, s_g24b, NULL, NULL, 44, 30, 0, 118, HINTS_ARROWS, INK); }
}

static void list_rows_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  int n = l->count();
  Row r;
  for (int i = l->sel - 2; i <= l->sel + 2; i++) {
    if (i < 0 || i >= n || i == l->sel) { continue; }
    memset(&r, 0, sizeof(r));
    l->row(i, &r);
    int cy = BAND_Y + BAND_H / 2 + (i - l->sel) * ROW_PITCH - ROWS_Y;
    fit_center(ctx, r.title, s_g18b, NULL, NULL, cy - 13, 24, ROWS_Y, 118, HINTS_ARROWS, MUTED);
  }
}

static void list_band_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  fill(ctx, layer_get_bounds(layer), BAND);
  Row r;
  memset(&r, 0, sizeof(r));
  l->row(l->sel, &r);
  fit_center(ctx, r.title, s_g24b, s_g18b, NULL, 0, 30, BAND_Y, 118, HINTS_ALL, GColorWhite);
  fit_center(ctx, r.sub, s_g18, s_g14, NULL, 28, 24, BAND_Y, 118, HINTS_ALL, GColorWhite);
}

static void list_top_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  graphics_context_set_fill_color(ctx, FAINT);
  graphics_fill_radial(ctx, layer_get_bounds(layer), GOvalScaleModeFitCircle, 6, 0, TRIG_MAX_ANGLE);
  triangle(ctx, HINT_UP, true, l->sel > 0 ? INK : FAINT);
  triangle(ctx, HINT_DOWN, false, l->sel + 1 < l->count() ? INK : FAINT);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, HINT_SEL, 4);
}

static void list_move(List *l, int d) {
  if (l->sel + d < 0 || l->sel + d >= l->count()) { return; }
  l->sel += d;
  layer_mark_dirty(l->base);
}

static void list_up(ClickRecognizerRef r, void *ctx) { list_move(ctx, -1); }
static void list_down(ClickRecognizerRef r, void *ctx) { list_move(ctx, 1); }
static void list_select(ClickRecognizerRef r, void *ctx) { ((List *)ctx)->select(((List *)ctx)->sel); }

static void list_clicks(void *ctx) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 150, list_up);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 150, list_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, list_select);
}

static Layer *list_layer(List *l, Layer *parent, GRect r, LayerUpdateProc proc) {
  Layer *layer = layer_create_with_data(r, sizeof(List *));
  *(List **)layer_get_data(layer) = l;
  layer_set_update_proc(layer, proc);
  layer_add_child(parent, layer);
  return layer;
}

static void list_load(Window *w) {
  List *l = window_get_user_data(w);
  Layer *root = window_get_root_layer(w);
  GRect b = layer_get_bounds(root);
  l->base = list_layer(l, root, b, list_base_draw);
  l->rows = list_layer(l, l->base, GRect(0, ROWS_Y, W, ROWS_H), list_rows_draw);
  l->band = list_layer(l, l->base, GRect(0, BAND_Y, W, BAND_H), list_band_draw);
  l->top = list_layer(l, l->base, b, list_top_draw);
}

static void list_unload(Window *w) {
  List *l = window_get_user_data(w);
  layer_destroy(l->top);
  layer_destroy(l->band);
  layer_destroy(l->rows);
  layer_destroy(l->base);
  l->base = NULL;
}

static void list_init(List *l) {
  l->win = window_create();
  window_set_background_color(l->win, BG);
  window_set_user_data(l->win, l);
  window_set_click_config_provider_with_context(l->win, list_clicks, l);
  window_set_window_handlers(l->win, (WindowHandlers){ .load = list_load, .unload = list_unload });
}

static void dirty(void) {
  if (s_home.base) { layer_mark_dirty(s_home.base); }
  if (s_recipe_layer) { layer_mark_dirty(s_recipe_layer); }
  if (s_timer_layer) { layer_mark_dirty(s_timer_layer); }
}

// ---------------------------------------------------------------- first screen: brews on the go, then the methods

static int running(void) { return s_run[SLOT_HOT].active + s_run[SLOT_COLD].active; }

// The slot shown in home row i, or -1 for a method.
static int home_slot(int i) {
  for (int s = 0; s < SLOTS; s++) {
    if (s_run[s].active && i-- == 0) { return s; }
  }
  return -1;
}

static int home_count(void) { return running() + METHODS; }

static void home_row(int i, Row *r) {
  int slot = home_slot(i);
  if (slot < 0) {
    const Method *m = &METHOD[i - running()];
    snprintf(r->title, sizeof(r->title), "%s", m->name);
    snprintf(r->sub, sizeof(r->sub), "%s", m->about);
    return;
  }
  Run *run = &s_run[slot];
  const Method *m = &METHOD[run->b.method];
  int step = run_step(run);
  if (run->done || step >= m->step_count) {
    snprintf(r->title, sizeof(r->title), "%s is ready", m->name);
    snprintf(r->sub, sizeof(r->sub), "%s", m->done);
    return;
  }
  snprintf(r->title, sizeof(r->title), "%s %s", m->name, run->paused ? "paused" : "on now");
  if (step < 0) { step = 0; }
  int left = brew_step_start(&run->b, step + 1) - run_pos_ms(run) / 1000;
  char t[16];
  if (left >= 3600) { snprintf(t, sizeof(t), "%d h %d min", left / 3600, left / 60 % 60); }
  else { fmt_clock(t, sizeof(t), left < 0 ? 0 : left); }
  snprintf(r->sub, sizeof(r->sub), "%s, %s left", m->steps[step].name, t);
}

static void home_head(char *e, size_t en, char *t, size_t tn) {
  snprintf(e, en, "BREW RING");
  snprintf(t, tn, "%s", running() ? "Brewing" : "What's brewing?");
}

static void open_timer(int slot) {
  s_show = slot;
  if (!window_stack_contains_window(s_timer_win)) { window_stack_push(s_timer_win, true); }
  dirty();
}

static void home_select(int i) {
  int slot = home_slot(i);
  if (slot >= 0) { open_timer(slot); return; }
  int m = i - running();
  Pref *p = &s_prefs.p[m];
  s_prefs.last_method = m;
  s_brew = (Brew){ .method = m, .roast = p->roast, .strength = p->strength, .dose = p->dose };
  s_roasts.sel = p->roast;
  window_stack_push(s_roasts.win, true);
}

// ---------------------------------------------------------------- roast

static int roast_count(void) { return ROASTS; }

static void roast_row(int i, Row *r) {
  Brew b = s_brew;
  b.roast = i;
  brew_clamp(&b);
  char temp[16], ratio[12];
  fmt_temp(temp, sizeof(temp), METHOD[b.method].temp_c[i]);
  fmt_ratio(ratio, sizeof(ratio), brew_ratio10(&b));
  snprintf(r->title, sizeof(r->title), "%s roast", ROAST_NAME[i]);
  snprintf(r->sub, sizeof(r->sub), "%s \xc2\xb7 %s", ratio, temp);
}

static void roast_head(char *e, size_t en, char *t, size_t tn) {
  snprintf(e, en, "%s", METHOD[s_brew.method].name);
  snprintf(t, tn, "Which roast?");
}

static void roast_select(int i) {
  s_brew.roast = i;
  brew_clamp(&s_brew);
  s_replace_asked = false;
  window_stack_push(s_recipe_win, true);
}

// ---------------------------------------------------------------- recipe card

static void number_g(GContext *ctx, int cx, int y, const char *label, int grams) {
  char buf[12];
  snprintf(buf, sizeof(buf), "%dg", grams);
  text(ctx, label, s_g14b, GRect(cx - 50, y, 100, 18), GTextAlignmentCenter, MUTED);
  text(ctx, buf, s_num, GRect(cx - 50, y + 12, 100, 42), GTextAlignmentCenter, INK);
}

static void recipe_update(Layer *layer, GContext *ctx) {
  const Method *m = &METHOD[s_brew.method];
  GRect b = layer_get_bounds(layer);
  fill(ctx, b, BG);
  graphics_context_set_fill_color(ctx, FAINT);
  graphics_fill_radial(ctx, b, GOvalScaleModeFitCircle, 6, 0, TRIG_MAX_ANGLE);
  char buf[64], temp[16], ratio[12];
  snprintf(buf, sizeof(buf), "%s \xc2\xb7 %s", m->name, ROAST_NAME[s_brew.roast]);
  fit_center(ctx, buf, s_g18b, s_g14b, NULL, 24, 24, 0, 118, HINTS_NONE, ACCENT);
  number_g(ctx, 80, 50, "COFFEE", s_brew.dose);
  number_g(ctx, 166, 50, is_shot(&s_brew) ? "IN THE CUP" : "WATER", brew_water(&s_brew));

  fmt_ratio(ratio, sizeof(ratio), brew_ratio10(&s_brew));
  snprintf(buf, sizeof(buf), "%s \xc2\xb7 %s", ratio, STRENGTH_NAME[s_brew.strength]);
  fit_center(ctx, buf, s_g18b, NULL, NULL, 106, 24, 0, 118, HINTS_ALL, ACCENT);
  fmt_temp(temp, sizeof(temp), m->temp_c[s_brew.roast]);
  if (is_shot(&s_brew)) { snprintf(buf, sizeof(buf), "%s \xc2\xb7 %d-%d s", temp, m->shot_from[s_brew.roast], brew_total(&s_brew)); }
  else {
    char t[16];
    fmt_long(t, sizeof(t), brew_total(&s_brew));
    snprintf(buf, sizeof(buf), "%s \xc2\xb7 %s", temp, t);
  }
  fit_center(ctx, buf, s_g18b, NULL, NULL, 128, 24, 0, 118, HINTS_ALL, INK);
  snprintf(buf, sizeof(buf), "%s grind", m->grind[s_brew.roast]);
  fit_center(ctx, buf, s_g18, NULL, NULL, 150, 24, 0, 118, HINTS_ALL, INK);

  Run *r = &s_run[slot_of(s_brew.method)];
  if (s_replace_asked) {
    snprintf(buf, sizeof(buf), "%s is still on", METHOD[r->b.method].name);
    fit_center(ctx, buf, s_g18b, s_g14b, NULL, 182, 24, 0, 118, HINTS_ARROWS, ACCENT);
    fit_center(ctx, "Select again to replace it", s_g14, NULL, NULL, 204, 18, 0, 118, HINTS_NONE, INK);
  } else {
    fit_center(ctx, "Up, Down: amount", s_g14, NULL, NULL, 184, 18, 0, 118, HINTS_ARROWS, MUTED);
    fit_center(ctx, "Hold Select: strength", s_g14, NULL, NULL, 202, 18, 0, 118, HINTS_NONE, MUTED);
  }
  triangle(ctx, HINT_UP, true, INK);
  triangle(ctx, HINT_DOWN, false, INK);
  play_icon(ctx, HINT_SEL, ACCENT);
}

static void recipe_changed(void) {
  Pref *p = &s_prefs.p[s_brew.method];
  brew_clamp(&s_brew);
  p->roast = s_brew.roast;
  p->strength = s_brew.strength;
  p->dose = s_brew.dose;
  s_replace_asked = false;
  layer_mark_dirty(s_recipe_layer);
}

static void recipe_up(ClickRecognizerRef r, void *c) { s_brew.dose += METHOD[s_brew.method].dose_step; recipe_changed(); }
static void recipe_down(ClickRecognizerRef r, void *c) { s_brew.dose -= METHOD[s_brew.method].dose_step; recipe_changed(); }
static void recipe_long(ClickRecognizerRef r, void *c) {
  s_brew.strength = (s_brew.strength + 1) % STRENGTHS;
  recipe_changed();
  vibes_short_pulse();
}
static void recipe_select(ClickRecognizerRef r, void *c) {
  Run *run = &s_run[slot_of(s_brew.method)];
  if (run->active && !run->done && !s_replace_asked) {
    s_replace_asked = true;
    layer_mark_dirty(s_recipe_layer);
    return;
  }
  recipe_changed();
  run_start(&s_brew);
  open_timer(slot_of(s_brew.method));
}

static void recipe_clicks(void *ctx) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 120, recipe_up);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 120, recipe_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, recipe_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 600, recipe_long, NULL);
}

static void recipe_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_recipe_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_recipe_layer, recipe_update);
  layer_add_child(root, s_recipe_layer);
  recipe_changed();
}

static void recipe_unload(Window *w) {
  layer_destroy(s_recipe_layer);
  s_recipe_layer = NULL;
}

// ---------------------------------------------------------------- timer

#define RING_W 12

static void arc(GContext *ctx, GRect b, int width, int32_t from, int32_t to, GColor c) {
  if (to <= from) { return; }
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_radial(ctx, b, GOvalScaleModeFitCircle, width, from, to);
}

// Espresso: a ring of 45 seconds with the good window marked in green.
#define SHOT_RING 45
static void draw_shot_ring(GContext *ctx, GRect b, const Run *r, int32_t pos) {
  int from = METHOD[r->b.method].shot_from[r->b.roast], to = brew_total(&r->b);
  arc(ctx, b, RING_W, 0, TRIG_MAX_ANGLE, FAINT);
  int32_t at = pos >= SHOT_RING * 1000 ? TRIG_MAX_ANGLE : (int32_t)((int64_t)TRIG_MAX_ANGLE * pos / (SHOT_RING * 1000));
  arc(ctx, b, RING_W, 0, at, ACCENT);
  arc(ctx, b, RING_W, TRIG_MAX_ANGLE * from / SHOT_RING, TRIG_MAX_ANGLE * to / SHOT_RING, GOOD);
  if (pos < SHOT_RING * 1000) { arc(ctx, b, RING_W, at > 500 ? at - 500 : 0, at + 500, INK); }
}

// The whole brew round the bezel, one arc per step: blue to pour, amber for the rest.
static void draw_ring(GContext *ctx, GRect b, const Run *r, int32_t pos) {
  if (is_shot(&r->b)) { draw_shot_ring(ctx, b, r, pos); return; }
  const Method *m = &METHOD[r->b.method];
  int64_t total = (int64_t)brew_total(&r->b) * 1000;
  int32_t gap = TRIG_MAX_ANGLE / 240;
  int32_t at = pos <= 0 ? 0 : pos >= total ? TRIG_MAX_ANGLE : (int32_t)(TRIG_MAX_ANGLE * (int64_t)pos / total);
  for (int i = 0; i < m->step_count; i++) {
    int32_t from = TRIG_MAX_ANGLE * (int64_t)brew_step_start(&r->b, i) * 1000 / total;
    int32_t to = TRIG_MAX_ANGLE * (int64_t)brew_step_start(&r->b, i + 1) * 1000 / total;
    if (to - from > 2 * gap) { to -= gap; }
    GColor c = m->steps[i].kind == K_POUR ? WATER : ACCENT;
    arc(ctx, b, 4, from, to, c);                          // to come: thin
    arc(ctx, b, RING_W, from, at < to ? at : to, c);      // done: thick
  }
}

static void timer_hints(GContext *ctx, const Run *r, int step) {
  if (r->done) { return; }
  if (is_shot(&r->b)) {
    graphics_context_set_fill_color(ctx, INK);
    graphics_fill_rect(ctx, GRect(HINT_SEL.x - 11, C - 5, 11, 11), 1, GCornersAll);
    return;
  }
  GPoint sel = GPoint(HINT_SEL.x - 6, C);
  if (r->paused) { play_icon(ctx, sel, ACCENT); }
  else {
    graphics_context_set_fill_color(ctx, INK);
    graphics_fill_rect(ctx, GRect(sel.x - 5, C - 6, 4, 13), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(sel.x + 2, C - 6, 4, 13), 0, GCornerNone);
  }
  triangle(ctx, GPoint(HINT_UP.x - 6, HINT_UP.y), true, step >= 0 ? INK : FAINT);
  triangle(ctx, GPoint(HINT_DOWN.x - 6, HINT_DOWN.y), false, INK);
}

static void big_time(GContext *ctx, const char *t, int y, GColor c) {
  text(ctx, t, s_big, GRect(24, y, W - 48, 66), GTextAlignmentCenter, c);
}

// "to 300g" with the number large.
static void water_line(GContext *ctx, int grams, int y) {
  char n[12];
  snprintf(n, sizeof(n), "%dg", grams);
  int a = fit_width("pour to", s_g18b), w = fit_width(n, s_num);
  int x = C - (a + 6 + w) / 2;
  text(ctx, "pour to", s_g18b, GRect(x, y + 14, a + 4, 24), GTextAlignmentLeft, WATER);
  text(ctx, n, s_num, GRect(x + a + 6, y, w + 6, 42), GTextAlignmentLeft, WATER);
}

static void draw_done(GContext *ctx, const Run *r) {
  const Method *m = &METHOD[r->b.method];
  char buf[64], t[16], ratio[12];
  int32_t real = (r->pos_ms - r->skipped_ms) / 1000;
  fmt_ratio(ratio, sizeof(ratio), brew_ratio10(&r->b));
  if (is_shot(&r->b)) {
    int from = m->shot_from[r->b.roast], to = brew_total(&r->b), s = r->pos_ms / 1000;
    const char *head = s < from ? "Ran fast" : s <= to ? "Good shot" : "Ran slow";
    const char *tip = s < from ? "Grind a little finer" : s <= to ? "Right in the window" : "Grind a little coarser";
    fit_center(ctx, head, s_g24b, NULL, NULL, 50, 30, 0, 112, HINTS_NONE, s >= from && s <= to ? GOOD : ACCENT);
    snprintf(t, sizeof(t), "%d", s);
    big_time(ctx, t, 78, INK);
    snprintf(buf, sizeof(buf), "seconds, aim for %d-%d", from, to);
    fit_center(ctx, buf, s_g18, NULL, NULL, 140, 24, 0, 112, HINTS_NONE, MUTED);
    fit_center(ctx, tip, s_g18b, NULL, NULL, 164, 24, 0, 112, HINTS_NONE, INK);
  } else {
    fit_center(ctx, "Coffee's ready", s_g24b, NULL, NULL, 50, 30, 0, 112, HINTS_NONE, GOOD);
    if (real >= 3600) {
      fmt_long(buf, sizeof(buf), real);
      fit_center(ctx, buf, s_g24b, NULL, NULL, 94, 30, 0, 112, HINTS_NONE, INK);
    } else {
      fmt_clock(t, sizeof(t), real);
      big_time(ctx, t, 78, INK);
    }
    fit_center(ctx, m->done, s_g24b, s_g18b, NULL, 142, 30, 0, 112, HINTS_NONE, INK);
  }
  snprintf(buf, sizeof(buf), "%dg \xc2\xb7 %dg \xc2\xb7 %s", r->b.dose, brew_water(&r->b), ratio);
  fit_center(ctx, buf, s_g18, NULL, NULL, 188, 24, 0, 112, HINTS_NONE, MUTED);
}

static void timer_update(Layer *layer, GContext *ctx) {
  Run *r = &s_run[s_show];
  GRect b = layer_get_bounds(layer);
  fill(ctx, b, BG);
  if (!r->active) { return; }
  const Method *m = &METHOD[r->b.method];
  int32_t pos = run_pos_ms(r);
  int step = run_step(r), n = m->step_count;
  char buf[64], t[16];
  draw_ring(ctx, b, r, pos);
  if (r->done || step >= n) {
    fit_center(ctx, m->name, s_g14b, NULL, NULL, 24, 18, 0, 112, HINTS_NONE, ACCENT);
    draw_done(ctx, r);
    return;
  }

  if (is_shot(&r->b)) {
    int from = m->shot_from[r->b.roast], to = brew_total(&r->b), s = pos / 1000;
    snprintf(buf, sizeof(buf), "%s \xc2\xb7 %s", m->name, ROAST_NAME[r->b.roast]);
    fit_center(ctx, buf, s_g14b, NULL, m->name, 24, 18, 0, 112, HINTS_NONE, ACCENT);
    fit_center(ctx, s < from ? "Pulling" : s < to ? "In the window" : "Stop now", s_g24b, NULL, NULL, 46, 30, 0, 110,
               HINTS_NONE, s < from ? INK : s < to ? GOOD : ACCENT);
    snprintf(t, sizeof(t), "%d", s);
    big_time(ctx, t, 76, INK);
    snprintf(buf, sizeof(buf), "Stop at %dg in the cup", brew_water(&r->b));
    fit_center(ctx, buf, s_g18b, NULL, NULL, 144, 24, 0, 110, HINTS_NONE, WATER);
    snprintf(buf, sizeof(buf), "Aim for %d-%d s", from, to);
    fit_center(ctx, buf, s_g18, NULL, NULL, 168, 24, 0, 110, HINTS_NONE, MUTED);
    fit_center(ctx, "Select: stop", s_g14, NULL, NULL, 200, 18, 0, 110, HINTS_NONE, MUTED);
    timer_hints(ctx, r, step);
    return;
  }

  int show = step < 0 ? 0 : step;
  const Step *s = &m->steps[show];
  snprintf(buf, sizeof(buf), "%s \xc2\xb7 %d of %d", m->name, show + 1, n);
  char alt[16];
  snprintf(alt, sizeof(alt), "Step %d of %d", show + 1, n);   // when a long method name doesn't fit
  fit_center(ctx, buf, s_g14b, NULL, alt, 22, 18, 0, 112, HINTS_NONE, r->paused ? MUTED : ACCENT);
  fit_center(ctx, step < 0 ? "Get ready" : s->name, s_g24b, s_g18b, NULL, 40, 30, 0, 110, HINTS_ARROWS,
             s->kind == K_POUR ? WATER : INK);

  int32_t left_ms = step < 0 ? -pos : brew_step_start(&r->b, step + 1) * 1000 - pos;
  int left = (left_ms + 999) / 1000;
  if (left >= 3600) { snprintf(t, sizeof(t), "%d:%02d", left / 3600, left / 60 % 60); }
  else { fmt_clock(t, sizeof(t), left); }
  big_time(ctx, t, 64, r->paused ? MUTED : INK);
  if (left >= 3600) { fit_center(ctx, "hours left", s_g14b, NULL, NULL, 124, 18, 0, 110, HINTS_ALL, MUTED); }

  int target = brew_step_water(&r->b, show);
  if (target) {
    water_line(ctx, target, 122);
    fit_center(ctx, s->note, s_g18, s_g14, NULL, 162, 24, 0, 110, HINTS_NONE, INK);
  } else {
    // The note may take two lines, clear of the pause and down hints.
    text(ctx, s->note, s_g18b, GRect(38, left >= 3600 ? 142 : 134, 168, 44), GTextAlignmentCenter, INK);
  }

  if (r->paused) {
    fit_center(ctx, "Paused", s_g18b, NULL, NULL, 184, 24, 0, 110, HINTS_ARROWS, ACCENT);
    fit_center(ctx, "Hold Select: end brew", s_g14, NULL, NULL, 206, 18, 0, 112, HINTS_NONE, MUTED);
    timer_hints(ctx, r, step);
    return;
  }
  if (show + 1 < n) {
    int w = brew_step_water(&r->b, show + 1);
    if (w) { snprintf(buf, sizeof(buf), "Next: pour to %dg", w); }
    else { snprintf(buf, sizeof(buf), "Next: %s", m->steps[show + 1].name); }
  } else { snprintf(buf, sizeof(buf), "Last step"); }
  fit_center(ctx, buf, s_g18, s_g14, NULL, 184, 24, 0, 110, HINTS_ARROWS, MUTED);
  if (brew_total(&r->b) >= 3600) {
    time_t end = r->t0_s + brew_total(&r->b);
    char clk[16];
    strftime(clk, sizeof(clk), clock_is_24h_style() ? "%a %H:%M" : "%a %l:%M %p", localtime(&end));
    snprintf(buf, sizeof(buf), "Ready %s", clk);
  } else {
    char tot[16];
    fmt_clock(t, sizeof(t), pos < 0 ? 0 : pos / 1000);
    fmt_clock(tot, sizeof(tot), brew_total(&r->b));
    snprintf(buf, sizeof(buf), "%s of %s", t, tot);
  }
  fit_center(ctx, buf, s_g14b, NULL, NULL, 208, 18, 0, 112, HINTS_NONE, MUTED);
  timer_hints(ctx, r, step);
}

static void to_home(void) {
  window_stack_remove(s_recipe_win, false);
  window_stack_remove(s_roasts.win, false);
  s_home.sel = running() + s_prefs.last_method;
  window_stack_remove(s_timer_win, true);
  dirty();
}

static void timer_select(ClickRecognizerRef rec, void *c) {
  Run *r = &s_run[s_show];
  if (!r->active || r->done) { run_clear(s_show); to_home(); return; }
  if (is_shot(&r->b)) {
    run_finish(s_show, run_pos_ms(r), time(NULL));
    vibes_short_pulse();
    run_schedule();
  } else { run_pause(r); }
  dirty();
}

static void timer_up(ClickRecognizerRef rec, void *c) {
  Run *r = &s_run[s_show];
  int step = run_step(r);
  if (!r->active || r->done || is_shot(&r->b) || step < 0) { return; }
  // Early in a step: the one before. Later: this one again.
  bool early = run_pos_ms(r) - brew_step_start(&r->b, step) * 1000 < 3000;
  run_jump(s_show, early && step > 0 ? step - 1 : step);
  dirty();
}

static void timer_down(ClickRecognizerRef rec, void *c) {
  Run *r = &s_run[s_show];
  if (!r->active || r->done || is_shot(&r->b)) { return; }
  if (r->paused) { run_pause(r); }
  run_jump(s_show, run_step(r) + 1);
  dirty();
}

static void timer_long(ClickRecognizerRef rec, void *c) {
  vibes_short_pulse();
  run_clear(s_show);
  to_home();
}

static void timer_back(ClickRecognizerRef rec, void *c) {
  // The brew keeps going; it's the first row on the first screen.
  Run *r = &s_run[s_show];
  if (r->done) { run_clear(s_show); to_home(); return; }
  to_home();
  s_home.sel = 0;
  dirty();
}

static void timer_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, timer_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, timer_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, timer_select);
  window_single_click_subscribe(BUTTON_ID_BACK, timer_back);
  window_long_click_subscribe(BUTTON_ID_SELECT, 700, timer_long, NULL);
}

static void timer_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_timer_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_timer_layer, timer_update);
  layer_add_child(root, s_timer_layer);
}

static void timer_unload(Window *w) {
  layer_destroy(s_timer_layer);
  s_timer_layer = NULL;
}

// ---------------------------------------------------------------- phone settings

static void inbox(DictionaryIterator *it, void *ctx) {
  theme_received(it);
  bool changed = false;
  theme_setting(it, MESSAGE_KEY_TempF, 1, &s_set.temp_f, &changed);
  theme_setting(it, MESSAGE_KEY_HeadsUp, 1, &s_set.heads_up, &changed);
  if (changed) { persist_write_data(PERSIST_SETTINGS, &s_set, sizeof(s_set)); }
  Window *top = window_stack_get_top_window();
  if (top) { layer_mark_dirty(window_get_root_layer(top)); }
}

static void tick(struct tm *t, TimeUnits u) { theme_tick(); dirty(); }

// ---------------------------------------------------------------- demo data (screenshots)

#ifdef DEMO
// Every screen in turn: a tap moves to the next. tools/demo_shots.sh takes the pictures.
static int s_demo;

static void demo_run(int method, int roast, int32_t pos) {
  int slot = slot_of(method);
  Run *r = &s_run[slot];
  memset(r, 0, sizeof(*r));
  r->active = 1;
  r->b = (Brew){ .method = method, .roast = roast, .dose = METHOD[method].dose };
  run_set_pos(r, pos);
  s_show = slot;
}

static void demo_show(void) {
  int i = s_demo;
  if (i == 0) { return; }
  if (i == 1) { s_home.sel = 2; dirty(); return; }
  if (i == 2) { s_brew = (Brew){ .method = M_V60, .roast = LIGHT, .dose = 30 }; window_stack_push(s_roasts.win, false); return; }
  i -= 3;
  if (i < METHODS * ROASTS) {   // recipe cards
    s_brew = (Brew){ .method = i / ROASTS, .roast = i % ROASTS, .dose = METHOD[i / ROASTS].dose };
    if (!window_stack_contains_window(s_recipe_win)) { window_stack_push(s_recipe_win, false); }
    layer_mark_dirty(s_recipe_layer);
    return;
  }
  i -= METHODS * ROASTS;
  if (!window_stack_contains_window(s_timer_win)) { window_stack_push(s_timer_win, false); }
  for (int m = 0; m < METHODS; m++) {   // every step, then the end
    int n = METHOD[m].step_count;
    Brew b = { .method = m, .roast = MEDIUM, .dose = METHOD[m].dose };
    if (i <= n) {
      int32_t pos = i == n ? brew_total(&b) * 1000
                           : brew_step_start(&b, i) * 1000 + brew_step_secs(&b, i) * 400;
      demo_run(m, MEDIUM, pos);
      if (i == n) { s_run[s_show].done = 1; s_run[s_show].pos_ms = m == M_ESPRESSO ? 27400 : pos; }
      dirty();
      return;
    }
    i -= n + 1;
  }
  if (i == 0) { demo_run(M_V60, LIGHT, 60000); s_run[0].paused = 1; s_run[0].pos_ms = 60000; dirty(); return; }
  if (i == 1) { demo_run(M_ESPRESSO, MEDIUM, 27000); dirty(); return; }
  if (i == 2) { demo_run(M_V60, LIGHT, 130000); demo_run(M_COLD, MEDIUM, 3600 * 1000 * 5); s_home.sel = 0; to_home(); s_home.sel = 0; dirty(); return; }
}

static void demo_tap(AccelAxisType axis, int32_t dir) { s_demo++; demo_show(); }
#endif

// ---------------------------------------------------------------- app

static void load_saved(void) {
  if (persist_exists(PERSIST_SETTINGS)) { persist_read_data(PERSIST_SETTINGS, &s_set, sizeof(s_set)); }
  for (int m = 0; m < METHODS; m++) { s_prefs.p[m] = (Pref){ .roast = MEDIUM, .dose = METHOD[m].dose }; }
#ifndef DEMO
  if (persist_get_size(PERSIST_PREFS) == (int)sizeof(s_prefs)) {
    persist_read_data(PERSIST_PREFS, &s_prefs, sizeof(s_prefs));
  }
  if (s_prefs.last_method >= METHODS) { s_prefs.last_method = 0; }
  for (int m = 0; m < METHODS; m++) {
    Pref *p = &s_prefs.p[m];
    if (p->roast >= ROASTS) { p->roast = MEDIUM; }
    if (p->strength >= STRENGTHS) { p->strength = STR_STANDARD; }
  }
  if (persist_get_size(PERSIST_RUNS) == (int)sizeof(s_run)) { persist_read_data(PERSIST_RUNS, s_run, sizeof(s_run)); }
  int32_t now = time(NULL);
  for (int i = 0; i < SLOTS; i++) {
    Run *r = &s_run[i];
    if (!r->active) { continue; }
    if (r->b.method >= METHODS || r->b.roast >= ROASTS || r->b.strength >= STRENGTHS) { memset(r, 0, sizeof(*r)); continue; }
    if (!r->done && !r->paused && is_shot(&r->b)) { memset(r, 0, sizeof(*r)); continue; }   // left mid-shot
    int32_t keep = i == SLOT_COLD ? KEEP_COLD_S : KEEP_DONE_S;
    int32_t end = r->done ? r->ended_s : r->paused ? now : r->t0_s + brew_total(&r->b);
    if (now > end + keep) { memset(r, 0, sizeof(*r)); continue; }
    s_step[i] = run_step(r);   // no buzz for steps that began while the app was closed
    if (!r->done && s_step[i] >= METHOD[r->b.method].step_count) { run_finish(i, brew_total(&r->b) * 1000, end); }
  }
#endif
}

static void init(void) {
  theme_load();
  load_saved();
  s_big = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_BIG_56));
  s_num = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_NUM_36));
  s_g14 = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  s_g14b = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  s_g18 = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  s_g18b = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_g24b = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);

  s_home = (List){ .count = home_count, .row = home_row, .head = home_head, .select = home_select };
  s_roasts = (List){ .count = roast_count, .row = roast_row, .head = roast_head, .select = roast_select };
  list_init(&s_home);
  list_init(&s_roasts);
  s_home.sel = running() ? 0 : s_prefs.last_method;

  s_recipe_win = window_create();
  window_set_background_color(s_recipe_win, BG);
  window_set_click_config_provider(s_recipe_win, recipe_clicks);
  window_set_window_handlers(s_recipe_win, (WindowHandlers){ .load = recipe_load, .unload = recipe_unload });
  s_timer_win = window_create();
  window_set_background_color(s_timer_win, BG);
  window_set_click_config_provider(s_timer_win, timer_clicks);
  window_set_window_handlers(s_timer_win, (WindowHandlers){ .load = timer_load, .unload = timer_unload });
  window_stack_push(s_home.win, false);

  WakeupId id;
  int32_t slot = 0;
  if (launch_reason() == APP_LAUNCH_WAKEUP && wakeup_get_launch_event(&id, &slot) && slot >= 0 && slot < SLOTS &&
      s_run[slot].active) {
    Run *r = &s_run[slot];
    int step = run_step(r);
    buzz(r->done ? -1 : step >= 0 ? METHOD[r->b.method].steps[step].kind : K_WAIT);
    open_timer(slot);
  } else if (running() == 1) {   // one brew on: straight to it
    open_timer(s_run[SLOT_HOT].active ? SLOT_HOT : SLOT_COLD);
  }

  tick_timer_service_subscribe(MINUTE_UNIT, tick);
#ifdef DEMO
  accel_tap_service_subscribe(demo_tap);
#else
  wakeup_cancel_all();   // the app itself buzzes while it's open
  run_schedule();
  app_message_register_inbox_received(inbox);
  app_message_open(256, 64);
#endif
}

static void deinit(void) {
#ifndef DEMO
  persist_write_data(PERSIST_PREFS, &s_prefs, sizeof(s_prefs));
  save_runs();
  schedule_wakeups();
#endif
  window_destroy(s_timer_win);
  window_destroy(s_recipe_win);
  window_destroy(s_roasts.win);
  window_destroy(s_home.win);
  fonts_unload_custom_font(s_big);
  fonts_unload_custom_font(s_num);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
