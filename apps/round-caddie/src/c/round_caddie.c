// Round Caddie: golf GPS for Pebble Round 2.
// The phone does GPS and course data; the watch shows distances and sends button presses.
//
// Every screen shares one look: white face, green ring, a small green eyebrow line and a
// bold title at the top, and button hints drawn next to the physical buttons
// (Back on the left; Up, Select, Down on the right).

#include <pebble.h>

enum { CMD_HELLO, CMD_FIND, CMD_SELECT, CMD_HOLE, CMD_MARK, CMD_ADD, CMD_UNDO, CMD_SCORECARD, CMD_END, CMD_LOOP, CMD_SET };
enum { TYPE_STATUS = 1, TYPE_ITEM, TYPE_HOLE, TYPE_CARD, TYPE_LOOP };

#define MAX_ITEMS 16
#define MAX_HOLES 36
#define W 260
#define C 130

// CI builds a preview with Auto as the default to photograph both modes.
#ifndef DEFAULT_THEME_MODE
#define DEFAULT_THEME_MODE THEME_LIGHT
#endif
#include "theme.h"

#define ACCENT      GColorIslamicGreen   // white text goes on this in both modes
#define ACCENT_DARK (s_dark ? GColorScreaminGreen : GColorDarkGreen)   // green text and arrows
#define BG          (s_dark ? GColorBlack : GColorWhite)
#define INK         (s_dark ? GColorWhite : GColorBlack)
#define MUTED       (s_dark ? GColorLightGray : GColorDarkGray)
#define FAINT       (s_dark ? GColorDarkGray : GColorLightGray)

typedef struct { char title[41]; char sub[32]; } Item;
typedef struct { int ref, par, strokes, putts; } CardRow;

static Item s_items[MAX_ITEMS];
static int s_item_count;
static char s_status[96] = "Starting...";

static struct {
  bool have;
  int hole, hole_count, prev, next, par, front, center, back, accuracy, strokes, shot, from_mark, units;
  char course[41];
} s_hole;

static CardRow s_card[MAX_HOLES];
static int s_card_count;
static bool s_card_loaded;
static Window *s_card_win, *s_edit_win;

static void send_cmd(int cmd, int arg);

static GFont s_font_big, s_font_med, s_g14, s_g14b, s_g18, s_g18b, s_g24b;

// ---------------------------------------------------------------- shared drawing

static void text(GContext *ctx, const char *t, GFont f, GRect r, GTextAlignment a, GColor c) {
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, t, f, r, GTextOverflowModeTrailingEllipsis, a, NULL);
}

static void centered(GContext *ctx, const char *t, GFont f, int y, int h, GColor c) {
  text(ctx, t, f, GRect(28, y, W - 56, h), GTextAlignmentCenter, c);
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

static void back_hint(GContext *ctx, GColor c) {
  GPoint pts[3] = { { 15, C }, { 23, C - 6 }, { 23, C + 6 } };
  GPathInfo info = { .num_points = 3, .points = pts };
  GPath *path = gpath_create(&info);
  graphics_context_set_fill_color(ctx, c);
  gpath_draw_filled(ctx, path);
  gpath_destroy(path);
}

// Hint positions sit just inside the ring, level with the buttons.
#define HINT_UP   GPoint(226, 76)
#define HINT_SEL  GPoint(240, C)
#define HINT_DOWN GPoint(226, 184)

static void frame(GContext *ctx, GRect b) {
  graphics_context_set_fill_color(ctx, BG);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
}

static void ring(GContext *ctx, GRect b) {
  graphics_context_set_fill_color(ctx, ACCENT);
  graphics_fill_radial(ctx, b, GOvalScaleModeFitCircle, 6, 0, TRIG_MAX_ANGLE);
}

static void header(GContext *ctx, const char *eyebrow, const char *title) {
  centered(ctx, eyebrow, s_g14b, 18, 18, ACCENT_DARK);
  centered(ctx, title, s_g24b, 32, 30, INK);
}

// ---------------------------------------------------------------- motion
// A tween eases an int offset back to 0, like the native menus and screens do.

typedef struct { int value, from; Layer *layer; Animation *anim; } Tween;

static void tween_update(Animation *a, const AnimationProgress p) {
  Tween *t = animation_get_context(a);
  t->value = t->from - (int)((int64_t)t->from * p / ANIMATION_NORMALIZED_MAX);
  if (t->layer) { layer_mark_dirty(t->layer); }
}

static void tween_stopped(Animation *a, bool finished, void *ctx) {
  Tween *t = ctx;
  if (t->anim == a) { t->anim = NULL; }
  t->value = 0;
  if (t->layer) { layer_mark_dirty(t->layer); }
}

static const AnimationImplementation s_tween_impl = { .update = tween_update };

static void tween_start(Tween *t, int from, uint32_t ms) {
  if (t->anim) { animation_unschedule(t->anim); t->anim = NULL; }
  t->from = from;
  t->value = from;
  Animation *a = animation_create();
  animation_set_duration(a, ms);
  animation_set_curve(a, AnimationCurveEaseOut);
  animation_set_implementation(a, &s_tween_impl);
  animation_set_handlers(a, (AnimationHandlers){ .stopped = tween_stopped }, t);
  t->anim = a;
  animation_schedule(a);
}

// ---------------------------------------------------------------- list screens
// The course list and the scorecard are the same component, built like the native
// round menu: the green band stays in the middle and the rows scroll through it.

#define ROW_PITCH 46
#define BAND_Y 100
#define BAND_H 60
#define ROWS_Y 62
#define ROWS_H 134

typedef struct {
  Window *win;
  Layer *base, *rows, *band, *top;
  int sel;
  Tween scroll;
  int (*count)(void);
  void (*row)(int i, char *title, size_t tn, char *sub, size_t sn, char *line, size_t ln);
  void (*head)(char *eyebrow, size_t en, char *title, size_t tn);
  const char *(*footer)(void);
  void (*select)(int i);
  void (*long_select)(int i);
} List;

static List s_courses, s_loops;
static Item s_loop_items[6];
static int s_loop_count;

static List *list_of(Layer *layer) { return *(List **)layer_get_data(layer); }

static void list_base_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  GRect b = layer_get_bounds(layer);
  frame(ctx, b);
  char eyebrow[48], title[48];
  l->head(eyebrow, sizeof(eyebrow), title, sizeof(title));
  header(ctx, eyebrow, title);
  if (l->count() == 0) {
    centered(ctx, s_status, s_g24b, 96, 70, MUTED);
    return;
  }
  const char *f = l->footer();
  if (f && f[0]) { text(ctx, f, s_g14, GRect(60, 196, 140, 36), GTextAlignmentCenter, MUTED); }
}

// Row i's centre, relative to the screen, while scrolling.
static int row_center(List *l, int i) {
  return BAND_Y + BAND_H / 2 + (i - l->sel) * ROW_PITCH + l->scroll.value;
}

static void list_rows_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  int n = l->count();
  char t[48], s[40], line[72];
  for (int i = l->sel - 2; i <= l->sel + 2; i++) {
    if (i < 0 || i >= n) { continue; }
    l->row(i, t, sizeof(t), s, sizeof(s), line, sizeof(line));
    int y = row_center(l, i) - ROWS_Y - 13;
    centered(ctx, line, s_g18b, y, 24, MUTED);
  }
}

static void list_band_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  int n = l->count();
  if (n == 0) { return; }
  graphics_context_set_fill_color(ctx, ACCENT);
  graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);
  char t[48], s[40], line[72];
  for (int i = l->sel - 1; i <= l->sel + 1; i++) {
    if (i < 0 || i >= n) { continue; }
    l->row(i, t, sizeof(t), s, sizeof(s), line, sizeof(line));
    int cy = row_center(l, i) - BAND_Y;
    if (i != l->sel) {
      // Neighbours only show here mid-scroll, in their one-line form.
      centered(ctx, line, s_g18b, cy - 13, 24, GColorWhite);
    } else if (s[0]) {
      centered(ctx, t, s_g24b, cy - 29, 30, GColorWhite);
      centered(ctx, s, s_g18, cy - 1, 24, GColorWhite);
    } else {
      centered(ctx, t, s_g24b, cy - 17, 30, GColorWhite);
    }
  }
}

static void list_top_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  GRect b = layer_get_bounds(layer);
  int n = l->count();
  ring(ctx, b);
  if (n == 0) { back_hint(ctx, MUTED); return; }
  triangle(ctx, HINT_UP, true, l->sel > 0 ? ACCENT_DARK : FAINT);
  triangle(ctx, HINT_DOWN, false, l->sel + 1 < n ? ACCENT_DARK : FAINT);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, HINT_SEL, 5);
  back_hint(ctx, GColorWhite);
}

static void list_dirty(List *l) {
  if (l->base) { layer_mark_dirty(l->base); }
}

static void list_move(List *l, int d) {
  int n = l->count();
  if (l->sel + d < 0 || l->sel + d >= n) { return; }
  l->sel += d;
  // Start where the old row was and glide into place.
  tween_start(&l->scroll, d * ROW_PITCH + l->scroll.value, 180);
}

static void list_up(ClickRecognizerRef r, void *ctx) { list_move(ctx, -1); }
static void list_down(ClickRecognizerRef r, void *ctx) { list_move(ctx, 1); }
static void list_select(ClickRecognizerRef r, void *ctx) {
  List *l = ctx;
  if (l->count() > 0 && l->select) { l->select(l->sel); }
}
static void list_long(ClickRecognizerRef r, void *ctx) {
  List *l = ctx;
  if (l->long_select) { l->long_select(l->sel); }
}

static void list_clicks(void *ctx) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 150, list_up);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 150, list_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, list_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 600, list_long, NULL);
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
  l->scroll.layer = l->base;
}

static void list_unload(Window *w) {
  List *l = window_get_user_data(w);
  if (l->scroll.anim) { animation_unschedule(l->scroll.anim); l->scroll.anim = NULL; }
  l->scroll.layer = NULL;
  l->scroll.value = 0;
  layer_destroy(l->top);
  layer_destroy(l->band);
  layer_destroy(l->rows);
  layer_destroy(l->base);
  l->base = NULL;
}

static void list_init(List *l) {
  l->win = window_create();
  window_set_user_data(l->win, l);
  window_set_click_config_provider_with_context(l->win, list_clicks, l);
  window_set_window_handlers(l->win, (WindowHandlers){ .load = list_load, .unload = list_unload });
}

// ---------------------------------------------------------------- hole screen

static Window *s_hole_win;
static Layer *s_canvas, *s_dist;
static Tween s_slide;
static bool s_help;
static bool s_help_shown __attribute__((unused));
static AppTimer *s_help_timer;

static void fmt_dist(char *buf, size_t n, int v) {
  if (v < 0) { snprintf(buf, n, "--"); } else { snprintf(buf, n, "%d", v); }
}

// Help card for the hold actions, each line level with its button.
static void draw_help(GContext *ctx, GRect b) {
  graphics_context_set_fill_color(ctx, GColorDarkGreen);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  centered(ctx, "HOLD A BUTTON TO", s_g14b, 24, 18, GColorWhite);
  text(ctx, "Undo stroke", s_g24b, GRect(40, 60, 170, 30), GTextAlignmentRight, GColorWhite);
  text(ctx, "Add putt", s_g24b, GRect(40, 104, 186, 30), GTextAlignmentRight, GColorWhite);
  text(ctx, "penalty: edit in card", s_g18, GRect(40, 130, 186, 22), GTextAlignmentRight, GColorWhite);
  text(ctx, "Scorecard", s_g24b, GRect(40, 168, 170, 30), GTextAlignmentRight, GColorWhite);
  triangle(ctx, HINT_UP, true, GColorWhite);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, HINT_SEL, 5);
  triangle(ctx, HINT_DOWN, false, GColorWhite);
  centered(ctx, "Press any button", s_g14, 212, 18, GColorWhite);
}

static void canvas_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  if (s_help) { draw_help(ctx, b); return; }
  frame(ctx, b);
  ring(ctx, b);

  char buf[48], num[12];

  if (!s_hole.have) {
    header(ctx, "ROUND CADDIE", "One moment");
    centered(ctx, s_status, s_g24b, 96, 70, MUTED);
    back_hint(ctx, MUTED);
    return;
  }

  if (s_hole.hole > 0) {
    if (s_hole.par > 0) { snprintf(buf, sizeof(buf), "Hole %d  ·  Par %d", s_hole.hole, s_hole.par); }
    else { snprintf(buf, sizeof(buf), "Hole %d", s_hole.hole); }
  } else {
    snprintf(buf, sizeof(buf), "Nearest green");
  }
  char eyebrow[48];
  snprintf(eyebrow, sizeof(eyebrow), "%s", s_hole.course);
  for (char *p = eyebrow; *p; p++) { if (*p >= 'a' && *p <= 'z') { *p -= 32; } }
  header(ctx, eyebrow, buf);

  graphics_context_set_stroke_color(ctx, FAINT);
  graphics_draw_line(ctx, GPoint(80, 200), GPoint(180, 200));
  if (s_hole.shot >= 0) {
    snprintf(buf, sizeof(buf), "Strokes %d  ·  Last %d", s_hole.strokes, s_hole.shot);
  } else if (s_hole.from_mark >= 0) {
    snprintf(buf, sizeof(buf), "Strokes %d  ·  %d so far", s_hole.strokes, s_hole.from_mark);
  } else {
    snprintf(buf, sizeof(buf), "Strokes %d", s_hole.strokes);
  }
  centered(ctx, buf, s_g18b, 202, 22, INK);

  // GPS quality as a dot and the accuracy in metres.
  GColor q = FAINT;
  if (s_hole.accuracy >= 0) {
    q = s_hole.accuracy <= 8 ? ACCENT : s_hole.accuracy <= 20 ? GColorChromeYellow : GColorRed;
    snprintf(buf, sizeof(buf), "GPS %d m", s_hole.accuracy);
  } else {
    snprintf(buf, sizeof(buf), "No GPS");
  }
  graphics_context_set_fill_color(ctx, q);
  graphics_fill_circle(ctx, GPoint(104, 233), 4);
  text(ctx, buf, s_g14, GRect(112, 223, 70, 18), GTextAlignmentLeft, MUTED);

  // Button hints: neighbouring hole numbers by the arrows, SHOT by Select.
  bool prev = s_hole.prev > 0;
  bool next = s_hole.next > 0;
  triangle(ctx, HINT_UP, true, prev ? ACCENT_DARK : FAINT);
  triangle(ctx, HINT_DOWN, false, next ? ACCENT_DARK : FAINT);
  if (prev) { snprintf(num, sizeof(num), "%d", s_hole.prev);
              text(ctx, num, s_g14b, GRect(186, 67, 30, 18), GTextAlignmentRight, ACCENT_DARK); }
  if (next) { snprintf(num, sizeof(num), "%d", s_hole.next);
              text(ctx, num, s_g14b, GRect(186, 175, 30, 18), GTextAlignmentRight, ACCENT_DARK); }
  graphics_context_set_fill_color(ctx, ACCENT);
  graphics_fill_circle(ctx, HINT_SEL, 5);
  text(ctx, "SHOT", s_g14b, GRect(196, 104, 38, 18), GTextAlignmentRight, ACCENT_DARK);
  back_hint(ctx, MUTED);
}

// The distances sit in their own clipped layer so a new hole can slide in from the
// direction of the button, like scrolling between items in a native app.
#define DIST_Y 62
#define DIST_H 136

static void dist_update(Layer *layer, GContext *ctx) {
  if (s_help || !s_hole.have) { return; }
  char buf[32], num[12];
  int o = s_slide.value - DIST_Y;
  // Back above, centre big in the middle, front below, the way rangefinders read.
  fmt_dist(num, sizeof(num), s_hole.back);
  snprintf(buf, sizeof(buf), "BACK  %s", num);
  centered(ctx, buf, s_font_med, 68 + o, 30, MUTED);

  fmt_dist(num, sizeof(num), s_hole.center);
  centered(ctx, num, s_font_big, 92 + o, 80, INK);
  GSize sz = graphics_text_layout_get_content_size(num, s_font_big, GRect(0, 0, W, 80),
                                                   GTextOverflowModeWordWrap, GTextAlignmentLeft);
  text(ctx, s_hole.units ? "M" : "YD", s_g18b, GRect(C + sz.w / 2 + 3, 142 + o, 40, 22),
       GTextAlignmentLeft, MUTED);

  fmt_dist(num, sizeof(num), s_hole.front);
  snprintf(buf, sizeof(buf), "FRONT  %s", num);
  centered(ctx, buf, s_font_med, 166 + o, 30, MUTED);
}

static void hide_help(void *data) {
  s_help_timer = NULL;
  s_help = false;
  if (s_canvas) { layer_mark_dirty(s_canvas); }
}

// While the help card is up, any press just closes it.
static bool help_swallow(void) {
  if (!s_help) { return false; }
  if (s_help_timer) { app_timer_cancel(s_help_timer); }
  hide_help(NULL);
  return true;
}

static void hole_up(ClickRecognizerRef r, void *c) { if (!help_swallow()) { send_cmd(CMD_HOLE, -1); } }
static void hole_down(ClickRecognizerRef r, void *c) { if (!help_swallow()) { send_cmd(CMD_HOLE, 1); } }
static void mark_shot(ClickRecognizerRef r, void *c) {
  if (help_swallow()) { return; }
  vibes_short_pulse();
  send_cmd(CMD_MARK, 0);
}
static void add_stroke(ClickRecognizerRef r, void *c) {
  if (help_swallow()) { return; }
  static const uint32_t seg[] = { 60, 80, 60 };
  vibes_enqueue_custom_pattern((VibePattern){ .durations = seg, .num_segments = 3 });
  send_cmd(CMD_ADD, 1);
}
static void undo_stroke(ClickRecognizerRef r, void *c) {
  if (help_swallow()) { return; }
  vibes_long_pulse();
  send_cmd(CMD_UNDO, 0);
}
static void open_card(ClickRecognizerRef r, void *c) {
  if (help_swallow()) { return; }
  s_card_loaded = false;
  send_cmd(CMD_SCORECARD, 0);
  window_stack_push(s_card_win, true);
}

static void hole_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, hole_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, hole_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, mark_shot);
  window_long_click_subscribe(BUTTON_ID_SELECT, 600, add_stroke, NULL);
  window_long_click_subscribe(BUTTON_ID_UP, 600, undo_stroke, NULL);
  window_long_click_subscribe(BUTTON_ID_DOWN, 600, open_card, NULL);
}

static void hole_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, canvas_update);
  layer_add_child(root, s_canvas);
  s_dist = layer_create(GRect(0, DIST_Y, W, DIST_H));
  layer_set_update_proc(s_dist, dist_update);
  layer_add_child(s_canvas, s_dist);
  s_slide.layer = s_canvas;
#ifndef DEMO
  // First time the hole screen opens, show the hold actions for a few seconds.
  if (!s_help_shown && !persist_exists(1)) {
    s_help_shown = true;
    s_help = true;
    s_help_timer = app_timer_register(5000, hide_help, NULL);
    persist_write_int(1, 1);
  }
#endif
}

static void hole_unload(Window *w) {
  if (s_help_timer) { app_timer_cancel(s_help_timer); s_help_timer = NULL; }
  s_help = false;
  if (s_slide.anim) { animation_unschedule(s_slide.anim); s_slide.anim = NULL; }
  s_slide.layer = NULL;
  s_slide.value = 0;
  layer_destroy(s_dist);
  layer_destroy(s_canvas);
  s_canvas = NULL;
}

// ---------------------------------------------------------------- course list

static int courses_count(void) { return s_item_count; }

static void courses_row(int i, char *t, size_t tn, char *s, size_t sn, char *line, size_t ln) {
  snprintf(t, tn, "%s", s_items[i].title);
  snprintf(s, sn, "%s", s_items[i].sub);
  snprintf(line, ln, "%s", s_items[i].title);
}

static void courses_head(char *e, size_t en, char *t, size_t tn) {
  snprintf(e, en, "ROUND CADDIE");
  snprintf(t, tn, s_item_count ? "Pick a course" : "Golf GPS");
}

static const char *courses_footer(void) { return "Hold the middle button to search again"; }

// ---------------------------------------------------------------- course picker
// For clubs with more than one course: pick which one to play.

static int loops_count(void) { return s_loop_count; }

static void loops_row(int i, char *t, size_t tn, char *s, size_t sn, char *line, size_t ln) {
  snprintf(t, tn, "%s", s_loop_items[i].title);
  snprintf(s, sn, "%s", s_loop_items[i].sub);
  snprintf(line, ln, "%s", s_loop_items[i].title);
}

static void loops_head(char *e, size_t en, char *t, size_t tn) {
  snprintf(e, en, "%d COURSES HERE", s_loop_count);
  snprintf(t, tn, "Which one?");
}

static const char *loops_footer(void) { return NULL; }

static void loops_select(int i) {
  s_hole.have = false;
  snprintf(s_status, sizeof(s_status), "Loading course...");
  send_cmd(CMD_LOOP, i);
  window_stack_push(s_hole_win, true);
  window_stack_remove(s_loops.win, false);
}

static void courses_select(int i) {
  s_hole.have = false;
  snprintf(s_status, sizeof(s_status), "Loading course...");
  send_cmd(CMD_SELECT, i);
  window_stack_push(s_hole_win, true);
}

static void courses_long(int i) {
  s_item_count = 0;
  s_courses.sel = 0;
  snprintf(s_status, sizeof(s_status), "Finding golf courses...");
  list_dirty(&s_courses);
  send_cmd(CMD_FIND, 0);
}

// ---------------------------------------------------------------- scorecard
// A paper-style card, nine holes a page: hole, par, score and putts in a grid, with the
// usual marks (circle for birdie, square for bogey). Up and Down move a cursor through the
// holes and on to a summary page; Select opens the editor for the hole under the cursor.

static Layer *s_card_layer, *s_edit_layer;
static int s_card_cursor;
static Tween s_card_slide;

#define PAGE 9

static void to_par(char *buf, size_t n, int diff) {
  if (diff == 0) { snprintf(buf, n, "E"); } else { snprintf(buf, n, "%+d", diff); }
}

// Strokes, par and putts over played holes in [from, to).
static int card_sum(int from, int to, int *par, int *putts) {
  int strokes = 0; *par = 0; *putts = 0;
  for (int i = from; i < to && i < s_card_count; i++) {
    if (s_card[i].strokes > 0) { strokes += s_card[i].strokes; *par += s_card[i].par; *putts += s_card[i].putts; }
  }
  return strokes;
}

static const char *score_name(int diff) {
  switch (diff) {
    case -3: return "Albatross"; case -2: return "Eagle"; case -1: return "Birdie"; case 0: return "Par";
    case 1: return "Bogey"; case 2: return "Double bogey"; case 3: return "Triple bogey";
  }
  return diff < 0 ? "Under par" : "Over par";
}

// Circle under par, square over par; doubled for two or more.
static void score_mark(GContext *ctx, GPoint c, int diff, GColor col) {
  if (diff == 0) { return; }
  graphics_context_set_stroke_color(ctx, col);
  graphics_context_set_stroke_width(ctx, 1);
  if (diff < 0) {
    graphics_draw_circle(ctx, c, 9);
    if (diff <= -2) { graphics_draw_circle(ctx, c, 11); }
  } else {
    graphics_draw_rect(ctx, GRect(c.x - 9, c.y - 9, 19, 19));
    if (diff >= 2) { graphics_draw_rect(ctx, GRect(c.x - 11, c.y - 11, 23, 23)); }
  }
}

static void card_page_title(int page, char *e, size_t en, char *t, size_t tn) {
  int from = page * PAGE, to = from + PAGE < s_card_count ? from + PAGE : s_card_count;
  bool eighteen = s_card_count == 18;
  if (s_card_count <= PAGE) { snprintf(e, en, "SCORECARD"); }
  else if (eighteen) { snprintf(e, en, page == 0 ? "FRONT NINE" : "BACK NINE"); }
  else { snprintf(e, en, "HOLES %d-%d", from + 1, to); }
  int par, putts, s = card_sum(from, to, &par, &putts);
  char tp[8];
  to_par(tp, sizeof(tp), s - par);
  const char *word = s_card_count <= PAGE ? "Total" : eighteen ? (page == 0 ? "Out" : "In") : "Total";
  if (s == 0) { snprintf(t, tn, "Not played yet"); }
  else if (par) { snprintf(t, tn, "%s %d  \xC2\xB7  %s", word, s, tp); }
  else { snprintf(t, tn, "%s %d", word, s); }
}

static void draw_card_page(GContext *ctx, int page, int dy) {
  int from = page * PAGE;
  int k = s_card_count - from < PAGE ? s_card_count - from : PAGE;
  char e[24], t[40], num[8];
  card_page_title(page, e, sizeof(e), t, sizeof(t));
  header(ctx, e, t);

  // Rows start below the Up hint and stop above the Down hint, which sit at the right edge.
  const int cw = 19, lw = 36;
  int x0 = C - (lw + k * cw) / 2;
  const int y_hole = 84, y_par = 102, y_score = 121, y_putt = 149, y_end = 167;
  // Cursor column.
  int cur = s_card_cursor - from;
  if (cur >= 0 && cur < k) {
    graphics_context_set_fill_color(ctx, ACCENT);
    graphics_fill_rect(ctx, GRect(x0 + lw + cur * cw, y_hole - 2 + dy, cw, y_end - y_hole + 4), 4, GCornersAll);
  }
  graphics_context_set_stroke_color(ctx, FAINT);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, GPoint(x0, y_score - 2 + dy), GPoint(x0 + lw + k * cw, y_score - 2 + dy));
  graphics_draw_line(ctx, GPoint(x0, y_putt - 1 + dy), GPoint(x0 + lw + k * cw, y_putt - 1 + dy));
  text(ctx, "Hole", s_g14b, GRect(x0, y_hole + dy, lw, 18), GTextAlignmentLeft, MUTED);
  text(ctx, "Par", s_g14, GRect(x0, y_par + dy, lw, 18), GTextAlignmentLeft, MUTED);
  text(ctx, "Score", s_g14, GRect(x0 - 2, y_score + 5 + dy, lw + 4, 18), GTextAlignmentLeft, INK);
  text(ctx, "Putts", s_g14, GRect(x0, y_putt + dy, lw, 18), GTextAlignmentLeft, MUTED);
  for (int j = 0; j < k; j++) {
    CardRow *r = &s_card[from + j];
    bool on = j == cur;
    int x = x0 + lw + j * cw;
    GColor ink = on ? GColorWhite : INK, muted = on ? GColorWhite : MUTED;
    snprintf(num, sizeof(num), "%d", r->ref > 0 ? r->ref : from + j + 1);
    text(ctx, num, s_g14b, GRect(x, y_hole + dy, cw, 18), GTextAlignmentCenter, muted);
    if (r->par) { snprintf(num, sizeof(num), "%d", r->par); } else { snprintf(num, sizeof(num), "-"); }
    text(ctx, num, s_g14, GRect(x, y_par + dy, cw, 18), GTextAlignmentCenter, muted);
    if (r->strokes > 0) {
      snprintf(num, sizeof(num), "%d", r->strokes);
      text(ctx, num, s_g18b, GRect(x - 2, y_score + 1 + dy, cw + 4, 22), GTextAlignmentCenter, ink);
      if (r->par) { score_mark(ctx, GPoint(x + cw / 2, y_score + 13 + dy), r->strokes - r->par, ink); }
      snprintf(num, sizeof(num), "%d", r->putts);
      text(ctx, num, s_g14, GRect(x, y_putt + dy, cw, 18), GTextAlignmentCenter, muted);
    } else {
      text(ctx, "\xC2\xB7", s_g18b, GRect(x, y_score + 1 + dy, cw, 22), GTextAlignmentCenter, on ? ink : FAINT);
    }
  }
  // The hole under the cursor, in words. Kept short so it clears the Down hint.
  if (cur >= 0 && cur < k) {
    CardRow *r = &s_card[s_card_cursor];
    char line[40];
    if (r->strokes == 0) { snprintf(line, sizeof(line), "Not played"); }
    else if (r->par) {
      snprintf(line, sizeof(line), "%s  \xC2\xB7  %d putt%s", score_name(r->strokes - r->par),
               r->putts, r->putts == 1 ? "" : "s");
    } else { snprintf(line, sizeof(line), "%d strokes", r->strokes); }
    centered(ctx, line, s_g18b, 170 + dy, 22, INK);
  }
  centered(ctx, "Middle button: edit", s_g14, 196 + dy, 18, MUTED);
}

static void draw_card_summary(GContext *ctx, int dy) {
  int par, putts, total = card_sum(0, s_card_count, &par, &putts);
  char t[40], line[48], tp[8];
  to_par(tp, sizeof(tp), total - par);
  if (total == 0) { snprintf(t, sizeof(t), "No strokes yet"); }
  else if (par) { snprintf(t, sizeof(t), "Total %d  \xC2\xB7  %s", total, tp); }
  else { snprintf(t, sizeof(t), "Total %d", total); }
  header(ctx, "SCORECARD", t);
  int y = 70 + dy;
  if (s_card_count == 18 && total) {
    int p1, u1, p2, u2;
    int out = card_sum(0, 9, &p1, &u1), in = card_sum(9, 18, &p2, &u2);
    char o[8], n[8];
    if (out) { snprintf(o, sizeof(o), "%d", out); } else { snprintf(o, sizeof(o), "-"); }
    if (in) { snprintf(n, sizeof(n), "%d", in); } else { snprintf(n, sizeof(n), "-"); }
    snprintf(line, sizeof(line), "Out %s  \xC2\xB7  In %s", o, n);
    centered(ctx, line, s_g18b, y, 22, INK); y += 24;
  }
  if (total) {
    int played = 0, under = 0, even = 0, bogey = 0, worse = 0;
    for (int i = 0; i < s_card_count; i++) {
      CardRow *r = &s_card[i];
      if (!r->strokes) { continue; }
      played++;
      if (!r->par) { continue; }
      int d = r->strokes - r->par;
      if (d < 0) { under++; } else if (d == 0) { even++; } else if (d == 1) { bogey++; } else { worse++; }
    }
    snprintf(line, sizeof(line), "%d putts  \xC2\xB7  %d of %d holes", putts, played, s_card_count);
    centered(ctx, line, s_g18b, y, 22, INK); y += 24;
    snprintf(line, sizeof(line), "Birdies %d  \xC2\xB7  Pars %d", under, even);
    centered(ctx, line, s_g18, y, 22, MUTED); y += 22;
    snprintf(line, sizeof(line), "Bogeys %d  \xC2\xB7  Worse %d", bogey, worse);
    centered(ctx, line, s_g18, y, 22, MUTED);
  }
  graphics_context_set_fill_color(ctx, ACCENT);
  graphics_fill_rect(ctx, GRect(0, 166 + dy, W, 46), 0, GCornerNone);
  centered(ctx, "End round", s_g24b, 166 + dy, 28, GColorWhite);
  centered(ctx, "Hold the middle button", s_g14, 192 + dy, 18, GColorWhite);
}

static void card_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  frame(ctx, b);
  if (!s_card_loaded) {
    header(ctx, "SCORECARD", "Loading");
  } else if (s_card_cursor >= s_card_count) {
    draw_card_summary(ctx, s_card_slide.value);
  } else {
    draw_card_page(ctx, s_card_cursor / PAGE, s_card_slide.value);
  }
  ring(ctx, b);
  bool up = s_card_loaded && s_card_cursor > 0, down = s_card_loaded && s_card_cursor < s_card_count;
  triangle(ctx, HINT_UP, true, up ? ACCENT_DARK : FAINT);
  triangle(ctx, HINT_DOWN, false, down ? ACCENT_DARK : FAINT);
  graphics_context_set_fill_color(ctx, s_card_loaded ? ACCENT : FAINT);
  graphics_fill_circle(ctx, HINT_SEL, 5);
  back_hint(ctx, MUTED);
}

static int card_page_of(int cursor) { return cursor >= s_card_count ? -1 : cursor / PAGE; }

static void card_move(int d) {
  if (!s_card_loaded) { return; }
  int n = s_card_cursor + d;
  if (n < 0 || n > s_card_count) { return; }
  int before = card_page_of(s_card_cursor);
  s_card_cursor = n;
  // A new page slides in from the button's side; moving within a page just moves the cursor.
  if (card_page_of(n) != before) { tween_start(&s_card_slide, d > 0 ? 40 : -40, 200); }
  layer_mark_dirty(s_card_layer);
}

static void card_up(ClickRecognizerRef r, void *c) { card_move(-1); }
static void card_down(ClickRecognizerRef r, void *c) { card_move(1); }

static int s_edit_strokes, s_edit_putts, s_edit_field;

static void card_select(ClickRecognizerRef r, void *c) {
  if (!s_card_loaded || s_card_cursor >= s_card_count) { return; }
  CardRow *row = &s_card[s_card_cursor];
  // An unplayed hole starts at par with two putts, so a par takes two presses.
  s_edit_strokes = row->strokes ? row->strokes : (row->par ? row->par : 4);
  s_edit_putts = row->strokes ? row->putts : 2;
  if (s_edit_putts > s_edit_strokes) { s_edit_putts = s_edit_strokes; }
  s_edit_field = 0;
  window_stack_push(s_edit_win, true);
}

static void card_long(ClickRecognizerRef r, void *c) {
  if (!s_card_loaded || s_card_cursor != s_card_count) { return; }
  send_cmd(CMD_END, 0);
  vibes_short_pulse();
  window_stack_remove(s_card_win, false);
  window_stack_remove(s_hole_win, true);
  send_cmd(CMD_HELLO, 0);
}

static void card_clicks(void *ctx) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 150, card_up);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 150, card_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, card_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 600, card_long, NULL);
}

static void card_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_card_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_card_layer, card_update);
  layer_add_child(root, s_card_layer);
  s_card_slide.layer = s_card_layer;
}

static void card_unload(Window *w) {
  if (s_card_slide.anim) { animation_unschedule(s_card_slide.anim); s_card_slide.anim = NULL; }
  s_card_slide.layer = NULL;
  s_card_slide.value = 0;
  layer_destroy(s_card_layer);
  s_card_layer = NULL;
}

static void card_dirty(void) { if (s_card_layer) { layer_mark_dirty(s_card_layer); } }

// ---------------------------------------------------------------- score editor
// Strokes and putts side by side; Up adds, Down takes away, Select moves to putts and
// then saves. Back leaves without changing anything.

static void edit_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  frame(ctx, b);
  CardRow *r = &s_card[s_card_cursor];
  char e[32], num[8];
  int ref = r->ref > 0 ? r->ref : s_card_cursor + 1;
  if (r->par) { snprintf(e, sizeof(e), "HOLE %d  \xC2\xB7  PAR %d", ref, r->par); }
  else { snprintf(e, sizeof(e), "HOLE %d", ref); }
  header(ctx, e, s_edit_field == 0 ? "How many strokes?" : "How many putts?");
  for (int f = 0; f < 2; f++) {
    int cx = C + (f == 0 ? -46 : 46);
    bool on = f == s_edit_field;
    if (on) {
      graphics_context_set_fill_color(ctx, ACCENT);
      graphics_fill_rect(ctx, GRect(cx - 38, 76, 76, 92), 10, GCornersAll);
    }
    snprintf(num, sizeof(num), "%d", f == 0 ? s_edit_strokes : s_edit_putts);
    text(ctx, num, s_font_big, GRect(cx - 38, 70, 76, 80), GTextAlignmentCenter, on ? GColorWhite : INK);
    text(ctx, f == 0 ? "STROKES" : "PUTTS", s_g14b, GRect(cx - 38, 146, 76, 18), GTextAlignmentCenter,
         on ? GColorWhite : MUTED);
  }
  if (r->par && s_edit_strokes > 0) {
    char line[32], tp[8];
    to_par(tp, sizeof(tp), s_edit_strokes - r->par);
    snprintf(line, sizeof(line), "%s  (%s)", score_name(s_edit_strokes - r->par), tp);
    centered(ctx, line, s_g18b, 176, 22, INK);
  }
  ring(ctx, b);
  text(ctx, "+", s_g24b, GRect(206, 58, 22, 28), GTextAlignmentRight, ACCENT_DARK);
  text(ctx, "\xE2\x80\x93", s_g24b, GRect(206, 168, 22, 28), GTextAlignmentRight, ACCENT_DARK);
  graphics_context_set_fill_color(ctx, ACCENT);
  graphics_fill_circle(ctx, HINT_SEL, 5);
  centered(ctx, s_edit_field == 0 ? "Middle button: next" : "Middle button: save", s_g14b, 198, 18, ACCENT_DARK);
  centered(ctx, "Back to cancel", s_g14, 214, 18, MUTED);
  back_hint(ctx, MUTED);
}

static void edit_change(int d) {
  if (s_edit_field == 0) {
    s_edit_strokes += d;
    if (s_edit_strokes < 0) { s_edit_strokes = 0; }
    if (s_edit_strokes > 15) { s_edit_strokes = 15; }
    if (s_edit_putts > s_edit_strokes) { s_edit_putts = s_edit_strokes; }
  } else {
    s_edit_putts += d;
    if (s_edit_putts < 0) { s_edit_putts = 0; }
    if (s_edit_putts > s_edit_strokes) { s_edit_putts = s_edit_strokes; }
  }
  layer_mark_dirty(s_edit_layer);
}

static void edit_up(ClickRecognizerRef r, void *c) { edit_change(1); }
static void edit_down(ClickRecognizerRef r, void *c) { edit_change(-1); }

static void edit_select(ClickRecognizerRef r, void *c) {
  if (s_edit_field == 0 && s_edit_strokes > 0) {
    s_edit_field = 1;
    layer_mark_dirty(s_edit_layer);
    return;
  }
  CardRow *row = &s_card[s_card_cursor];
  row->strokes = s_edit_strokes;
  row->putts = s_edit_strokes ? s_edit_putts : 0;
  send_cmd(CMD_SET, s_card_cursor * 10000 + row->strokes * 100 + row->putts);
  vibes_short_pulse();
  window_stack_pop(true);
  card_dirty();
}

static void edit_clicks(void *ctx) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 150, edit_up);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 150, edit_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, edit_select);
}

static void edit_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_edit_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_edit_layer, edit_update);
  layer_add_child(root, s_edit_layer);
}

static void edit_unload(Window *w) {
  layer_destroy(s_edit_layer);
  s_edit_layer = NULL;
}

// ---------------------------------------------------------------- messaging

static void send_cmd(int cmd, int arg) {
#ifndef DEMO
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) { return; }
  dict_write_int32(it, MESSAGE_KEY_Cmd, cmd);
  dict_write_int32(it, MESSAGE_KEY_Arg, arg);
  app_message_outbox_send();
#endif
}

static int32_t get_int(DictionaryIterator *it, uint32_t key, int32_t def) {
  Tuple *t = dict_find(it, key);
  return t ? t->value->int32 : def;
}

static void get_str(DictionaryIterator *it, uint32_t key, char *dst, size_t n) {
  Tuple *t = dict_find(it, key);
  if (t && t->type == TUPLE_CSTRING) { strncpy(dst, t->value->cstring, n - 1); dst[n - 1] = 0; }
}

static void parse_card(const char *s) {
  s_card_count = 0;
  while (*s && s_card_count < MAX_HOLES) {
    CardRow *r = &s_card[s_card_count++];
    r->ref = atoi(s); while (*s && *s != ':') { s++; } if (*s) { s++; }
    r->par = atoi(s); while (*s && *s != ':') { s++; } if (*s) { s++; }
    r->strokes = atoi(s); while (*s && *s != ':' && *s != ',') { s++; }
    r->putts = 0;
    if (*s == ':') { s++; r->putts = atoi(s); }
    while (*s && *s != ',') { s++; } if (*s) { s++; }
  }
  s_card_loaded = true;
}


static void inbox_received(DictionaryIterator *it, void *ctx) {
#ifdef DEMO
  return;  // sample data only; the emulator's phone side would overwrite it
#endif
  theme_received(it);
  int type = get_int(it, MESSAGE_KEY_Type, 0);
  if (type == TYPE_STATUS) {
    // Only shown while nothing else is: a status during a round must not blank the distances.
    get_str(it, MESSAGE_KEY_Text, s_status, sizeof(s_status));
    list_dirty(&s_courses);
    if (s_canvas) { layer_mark_dirty(s_canvas); }
  } else if (type == TYPE_ITEM) {
    int i = get_int(it, MESSAGE_KEY_Index, 0);
    if (i == 0) { s_item_count = 0; }
    if (i < MAX_ITEMS && i == s_item_count) {
      get_str(it, MESSAGE_KEY_Text, s_items[i].title, sizeof(s_items[i].title));
      s_items[i].sub[0] = 0;
      get_str(it, MESSAGE_KEY_Sub, s_items[i].sub, sizeof(s_items[i].sub));
      s_item_count = i + 1;
    }
    list_dirty(&s_courses);
  } else if (type == TYPE_HOLE) {
    int prev_hole = s_hole.hole;
    bool was_shown = s_hole.have;
    s_hole.have = true;
    s_hole.hole = get_int(it, MESSAGE_KEY_Hole, 0);
    s_hole.hole_count = get_int(it, MESSAGE_KEY_HoleCount, 0);
    s_hole.prev = get_int(it, MESSAGE_KEY_Prev, 0);
    s_hole.next = get_int(it, MESSAGE_KEY_Next, 0);
    s_hole.par = get_int(it, MESSAGE_KEY_Par, 0);
    s_hole.front = get_int(it, MESSAGE_KEY_Front, -1);
    s_hole.center = get_int(it, MESSAGE_KEY_Center, -1);
    s_hole.back = get_int(it, MESSAGE_KEY_Back, -1);
    s_hole.accuracy = get_int(it, MESSAGE_KEY_Accuracy, -1);
    s_hole.strokes = get_int(it, MESSAGE_KEY_Strokes, 0);
    s_hole.shot = get_int(it, MESSAGE_KEY_Shot, -1);
    s_hole.from_mark = get_int(it, MESSAGE_KEY_FromMark, -1);
    s_hole.units = get_int(it, MESSAGE_KEY_Units, 0);
    get_str(it, MESSAGE_KEY_Text, s_hole.course, sizeof(s_hole.course));
    if (get_int(it, MESSAGE_KEY_Vibe, 0) && prev_hole != s_hole.hole) { vibes_double_pulse(); }
    if (s_canvas && was_shown && prev_hole > 0 && s_hole.hole > 0 && prev_hole != s_hole.hole) {
      tween_start(&s_slide, s_hole.hole > prev_hole ? 60 : -60, 220);
    }
    if (s_canvas) { layer_mark_dirty(s_canvas); }
  } else if (type == TYPE_LOOP) {
    int i = get_int(it, MESSAGE_KEY_Index, 0);
    if (i == 0) {
      s_loop_count = 0;
      s_loops.sel = 0;
      // Swap the loading screen for the picker; Back from it returns to the course list.
      if (window_stack_contains_window(s_hole_win)) { window_stack_remove(s_hole_win, false); }
      if (!window_stack_contains_window(s_loops.win)) { window_stack_push(s_loops.win, true); }
    }
    if (i < 6 && i == s_loop_count) {
      get_str(it, MESSAGE_KEY_Text, s_loop_items[i].title, sizeof(s_loop_items[i].title));
      s_loop_items[i].sub[0] = 0;
      get_str(it, MESSAGE_KEY_Sub, s_loop_items[i].sub, sizeof(s_loop_items[i].sub));
      s_loop_count = i + 1;
    }
    list_dirty(&s_loops);
  } else if (type == TYPE_CARD) {
    static char buf[512];
    buf[0] = 0;
    get_str(it, MESSAGE_KEY_Text, buf, sizeof(buf));
    bool first = !s_card_loaded;
    parse_card(buf);
    // Open on the hole being played; later updates (after an edit) keep the cursor.
    if (first) { s_card_cursor = get_int(it, MESSAGE_KEY_Index, 0); }
    if (s_card_cursor > s_card_count) { s_card_cursor = s_card_count; }
    card_dirty();
  }
}

// ---------------------------------------------------------------- demo data for screenshots

#ifdef DEMO
// Tap 1: help card. Tap 2: scorecard. Tap 3: score editor. Tap 4: round summary.
// Tap 5: course list. Tap 6: course picker.
static int s_demo_step;
static void demo_tap(AccelAxisType axis, int32_t dir) {
  if (s_demo_step == 0) { s_help = true; layer_mark_dirty(s_canvas); }
  else if (s_demo_step == 1) { s_help = false; window_stack_push(s_card_win, false); }
  else if (s_demo_step == 2) { card_select(NULL, NULL); s_edit_field = 1; }
  else if (s_demo_step == 3) {
    window_stack_remove(s_edit_win, false);
    s_card_cursor = s_card_count;
    card_dirty();
  } else if (s_demo_step == 4) {
    window_stack_remove(s_card_win, false);
    window_stack_remove(s_hole_win, false);
  } else if (s_demo_step == 5) {
    strncpy(s_loop_items[0].title, "East course", sizeof(s_loop_items[0].title) - 1);
    strncpy(s_loop_items[0].sub, "18 holes \xC2\xB7 par 71 \xC2\xB7 nearest", sizeof(s_loop_items[0].sub) - 1);
    strncpy(s_loop_items[1].title, "West course", sizeof(s_loop_items[1].title) - 1);
    strncpy(s_loop_items[1].sub, "18 holes  \xC2\xB7  par 71", sizeof(s_loop_items[1].sub) - 1);
    s_loop_count = 2;
    window_stack_push(s_loops.win, false);
  }
  s_demo_step++;
}
static void demo_fill(void) {
  const char *names[] = { "Resume round", "Westfield Links", "Hollow Oak", "Nearest green" };
  const char *subs[] = { "Westfield Links  ·  hole 7", "0.4 mi away", "3.2 mi away", "Any course" };
  for (int i = 0; i < 4; i++) {
    strncpy(s_items[i].title, names[i], sizeof(s_items[i].title) - 1);
    strncpy(s_items[i].sub, subs[i], sizeof(s_items[i].sub) - 1);
  }
  s_item_count = 4;
  s_courses.sel = 1;
  s_hole.have = true; s_hole.hole = 7; s_hole.hole_count = 18; s_hole.prev = 6; s_hole.next = 8; s_hole.par = 4;
  s_hole.front = 141; s_hole.center = 152; s_hole.back = 166; s_hole.accuracy = 4;
  s_hole.strokes = 1; s_hole.shot = -1; s_hole.from_mark = 238; s_hole.units = 0;
  strncpy(s_hole.course, "Westfield Links", sizeof(s_hole.course) - 1);
  parse_card("1:4:5:2,2:3:3:2,3:5:6:2,4:4:4:2,5:4:5:3,6:3:2:1,7:4:0:0,8:5:0:0,9:4:0:0,"
             "10:4:0:0,11:3:0:0,12:5:0:0,13:4:0:0,14:4:0:0,15:3:0:0,16:5:0:0,17:4:0:0,18:4:0:0");
  s_card_cursor = 4;
  accel_tap_service_subscribe(demo_tap);
}
#endif

// ---------------------------------------------------------------- app

static void tick(struct tm *t, TimeUnits u) { theme_tick(); }

static void init(void) {
  theme_load();
  s_font_big = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_BIG_72));
  s_font_med = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_MED_24));
  s_g14 = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  s_g14b = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  s_g18 = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  s_g18b = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_g24b = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);

  s_courses = (List){ .count = courses_count, .row = courses_row, .head = courses_head,
                      .footer = courses_footer, .select = courses_select, .long_select = courses_long };
  list_init(&s_courses);
  s_card_win = window_create();
  window_set_click_config_provider(s_card_win, card_clicks);
  window_set_window_handlers(s_card_win, (WindowHandlers){ .load = card_load, .unload = card_unload });
  s_edit_win = window_create();
  window_set_click_config_provider(s_edit_win, edit_clicks);
  window_set_window_handlers(s_edit_win, (WindowHandlers){ .load = edit_load, .unload = edit_unload });
  s_loops = (List){ .count = loops_count, .row = loops_row, .head = loops_head,
                    .footer = loops_footer, .select = loops_select };
  list_init(&s_loops);

  s_hole_win = window_create();
  window_set_click_config_provider(s_hole_win, hole_clicks);
  window_set_window_handlers(s_hole_win, (WindowHandlers){ .load = hole_load, .unload = hole_unload });

  app_message_register_inbox_received(inbox_received);
  app_message_open(1024, 64);

  tick_timer_service_subscribe(MINUTE_UNIT, tick);
  window_stack_push(s_courses.win, true);
#ifdef DEMO
  demo_fill();
  window_stack_push(s_hole_win, false);
#endif
}

static void deinit(void) {
  window_destroy(s_edit_win);
  window_destroy(s_card_win);
  window_destroy(s_loops.win);
  window_destroy(s_hole_win);
  window_destroy(s_courses.win);
  fonts_unload_custom_font(s_font_big);
  fonts_unload_custom_font(s_font_med);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
