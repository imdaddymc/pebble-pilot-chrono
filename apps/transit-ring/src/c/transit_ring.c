// Transit Ring: live departures and trip steps for Pebble Round 2.
// The phone finds stops, fetches live times and plans trips; the watch draws and takes buttons.
//
// Main screen: the nearest stop, its next departure as a big countdown, and every departure in
// the next hour as a coloured dot around the bezel (top = now, a full turn = 60 minutes).
// Up/Down: previous/next stop. Select: all departures. Hold Select: plan a trip. Back: exit.

#include <pebble.h>

enum { CMD_HELLO, CMD_STOP, CMD_REFRESH, CMD_PLACES, CMD_GO, CMD_TRIP, CMD_SPOKEN, CMD_TRIP_END, CMD_AT_STEP };
enum { ROLE_WALK, ROLE_BOARD, ROLE_ALIGHT, ROLE_ARRIVE };
enum { TYPE_STATUS = 1, TYPE_STOP, TYPE_DEP, TYPE_PLACE, TYPE_TRIP, TYPE_STEP, TYPE_PROGRESS };
enum { ALERT_NONE, ALERT_AT_STOP, ALERT_ON_BOARD, ALERT_GET_OFF_NEXT, ALERT_OFF, ALERT_ARRIVED };
enum { SCREEN_STOPS, SCREEN_PLACES, SCREEN_TRIPS };
enum { KIND_BUS, KIND_STREETCAR, KIND_SUBWAY, KIND_RAIL, KIND_OTHER, KIND_WALK, KIND_ARRIVE };

#define W 260
#define C 130
#define MAX_STOPS 8
#define MAX_DEPS 12
#define MAX_PLACES 10
#define MAX_TRIPS 5
#define MAX_STEPS 14
#define REFRESH_MS 30000
#define STEP_TICK_MS 15000
#define REMIND_BEFORE_S 120

// CI builds a preview with Auto as the default to photograph both modes.
#ifndef DEFAULT_THEME_MODE
#define DEFAULT_THEME_MODE THEME_DARK
#endif
#include "theme.h"

#define BG     (s_dark ? GColorBlack : GColorWhite)
#define INK    (s_dark ? GColorWhite : GColorBlack)
#define MUTED  (s_dark ? GColorLightGray : GColorDarkGray)
#define FAINT  (s_dark ? GColorDarkGray : GColorLightGray)
#define ACCENT (s_dark ? GColorPictonBlue : GColorCobaltBlue)
#define BAND   GColorCobaltBlue   // white text goes on this in both modes
#define WARN   (s_dark ? GColorChromeYellow : GColorWindsorTan)   // yellow text is lost on white
#define GOOD   (s_dark ? GColorScreaminGreen : GColorIslamicGreen)
#define LATE   (s_dark ? GColorSunsetOrange : GColorDarkCandyAppleRed)

#include "fit.h"

typedef struct { char name[41]; char sub[32]; } Stop;
typedef struct { char route[7]; char to[31]; char sub[25]; int32_t epoch; bool live; int8_t delay; GColor colour; int kind; } Dep;
typedef struct { char title[31]; char sub[32]; } Place;
typedef struct { char title[31]; char sub[32]; int32_t board, end; } Trip;
typedef struct { char route[7]; char title[49]; char sub[49]; int32_t epoch; bool live; int8_t delay; GColor colour; int kind; int8_t role; int32_t end; } Step;

static Stop s_stops[MAX_STOPS];
static int s_stop_count, s_stop;
static Dep s_deps[MAX_DEPS];
static int s_dep_count, s_dep_stop = -1;
static Place s_places[MAX_PLACES];
static int s_place_count;
static bool s_place_results;
static Trip s_trips[MAX_TRIPS];
static int s_trip_count, s_trip;
static Step s_steps[MAX_STEPS];
static int s_step_count, s_step;
static char s_status[64] = "Finding stops near you...";
static char s_place_status[64] = "Loading places...";
static char s_trip_status[64] = "Planning...";
static char s_place_name[31];
static bool s_following;            // the phone is following this trip by GPS
static int s_auto_step;             // furthest step trip mode has reached (phone or watch clock)
static int s_stops_left = -1;       // stops left on the current ride, from the phone
static char s_gps[20];              // how well the phone sees you ("GPS 12 m")
static int32_t s_last_phone;        // when the phone last said it is following
static int s_warned_step = -1;      // the get-off step already buzzed for
static int s_walk_left = -1;        // seconds of walking left to the stop, from the phone's GPS
static int32_t s_peek_until;        // looking at another step by hand: snap back at this time
static AppTimer *s_peek_timer, *s_sec_timer;
#define PEEK_S 30
#define PHONE_QUIET_S 100           // after this long without the phone, the watch follows by the clock
static char s_banner[61];
static int s_banner_alert;
static AppTimer *s_banner_timer;

static GFont s_big, s_route28, s_route20, s_g14, s_g14b, s_g18, s_g18b, s_g24b, s_g28b;
static AppTimer *s_refresh;
static DictationSession *s_dictation;

static void send_cmd(int cmd, int arg);
static void send_text(int cmd, const char *t);

// ---------------------------------------------------------------- shared drawing

static void text(GContext *ctx, const char *t, GFont f, GRect r, GTextAlignment a, GColor c) {
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, t, f, r, GTextOverflowModeTrailingEllipsis, a, NULL);
}

static void centered(GContext *ctx, const char *t, GFont f, int y, int h, GColor c) {
  text(ctx, t, f, GRect(30, y, W - 60, h), GTextAlignmentCenter, c);
}

static int text_width(const char *t, GFont f) {
  return graphics_text_layout_get_content_size(t, f, GRect(0, 0, W, 40), GTextOverflowModeTrailingEllipsis,
                                               GTextAlignmentLeft).w;
}

static bool is_light(GColor c) {
  // Perceived brightness from the 2-bit channels.
  int y = c.r * 3 + c.g * 6 + c.b * 1;
  return y >= 15;
}

static int32_t now_s(void) { return (int32_t)time(NULL); }

static int mins_until(int32_t epoch) {
  int d = epoch - now_s();
  return d <= 30 ? 0 : (d + 30) / 60;
}

static void fmt_clock(char *buf, size_t n, int32_t epoch) {
  time_t t = epoch;
  strftime(buf, n, clock_is_24h_style() ? "%H:%M" : "%l:%M", localtime(&t));
  if (buf[0] == ' ') { memmove(buf, buf + 1, strlen(buf)); }
}

static const char *chip_text(const char *route, int kind) {
  return route[0] ? route : (kind == KIND_WALK ? "WALK" : "");
}

static int chip_width(const char *route, int kind, GFont f, int h) {
  const char *t = chip_text(route, kind);
  if (!t[0]) { return 0; }
  int w = text_width(t, f) + h / 2 + 4;
  return w < h + 4 ? h + 4 : w;
}

// A rounded route badge centred on (cx, cy). Returns its width.
static int chip(GContext *ctx, const char *route, GColor colour, int kind, GFont f, int cx, int cy, int h) {
  const char *t = chip_text(route, kind);
  if (!t[0]) { return 0; }
  int w = chip_width(route, kind, f, h);
  GRect r = GRect(cx - w / 2, cy - h / 2, w, h);
  graphics_context_set_fill_color(ctx, colour);
  graphics_fill_rect(ctx, r, kind == KIND_SUBWAY ? h / 2 : 5, GCornersAll);
  GColor ink = is_light(colour) ? GColorBlack : GColorWhite;
  int fh = f == s_route28 ? 28 : 20;
  text(ctx, t, f, GRect(r.origin.x, cy - fh / 2 - fh / 6 - 1, w, fh + 6), GTextAlignmentCenter, ink);
  return w;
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

#define HINT_UP   GPoint(222, 72)
#define HINT_SEL  GPoint(238, C)
#define HINT_DOWN GPoint(222, 188)

static void hints(GContext *ctx, bool up, bool down, bool sel) {
  triangle(ctx, HINT_UP, true, up ? INK : FAINT);
  triangle(ctx, HINT_DOWN, false, down ? INK : FAINT);
  if (sel) {
    graphics_context_set_fill_color(ctx, INK);
    graphics_fill_circle(ctx, HINT_SEL, 4);
  }
}

static void bezel(GContext *ctx, GRect b, GColor c, int width) {
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_radial(ctx, b, GOvalScaleModeFitCircle, width, 0, TRIG_MAX_ANGLE);
}

// The time of day in a small notch at the top of every screen, in the system font so it never
// reads as one of the countdowns.
#define MAX_CLOCKS 6
static Layer *s_clocks[MAX_CLOCKS];
static Layer *s_stop_clock, *s_step_clock;
static void clock_draw(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  bool bottom = layer_get_frame(layer).origin.y > C;
  graphics_context_set_fill_color(ctx, BG);
  graphics_fill_rect(ctx, GRect(0, 0, b.size.w, b.size.h), 9, bottom ? GCornersTop : GCornersBottom);
  char t[8];
  fmt_clock(t, sizeof(t), now_s());
  text(ctx, t, s_g18b, GRect(0, bottom ? -2 : -3, b.size.w, 22), GTextAlignmentCenter, INK);
}
// The nearest-stop screen keeps the top of its ring ("now") clear, so its clock sits at the bottom.
static Layer *clock_add_at(Window *w, bool bottom) {
  Layer *l = layer_create(bottom ? GRect(C - 30, W - 22, 60, 22) : GRect(C - 30, 0, 60, 21));
  layer_set_update_proc(l, clock_draw);
  layer_add_child(window_get_root_layer(w), l);
  for (int i = 0; i < MAX_CLOCKS; i++) { if (!s_clocks[i]) { s_clocks[i] = l; break; } }
  return l;
}
static Layer *clock_add(Window *w) { return clock_add_at(w, false); }
static void clock_remove(Layer *l) {
  if (!l) { return; }
  for (int i = 0; i < MAX_CLOCKS; i++) { if (s_clocks[i] == l) { s_clocks[i] = NULL; } }
  layer_destroy(l);
}
static void clocks_dirty(void) {
  for (int i = 0; i < MAX_CLOCKS; i++) { if (s_clocks[i]) { layer_mark_dirty(s_clocks[i]); } }
}

// ---------------------------------------------------------------- motion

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

// ---------------------------------------------------------------- stop screen

static Window *s_stop_win;
static Layer *s_stop_layer;
static Tween s_stop_slide;

static void draw_ring(GContext *ctx, GRect b) {
  bezel(ctx, b, FAINT, 14);
  // Five-minute ticks.
  GRect mid = grect_inset(b, GEdgeInsets(7));
  graphics_context_set_fill_color(ctx, BG);
  for (int m = 5; m < 60; m += 5) {
    GPoint p = gpoint_from_polar(mid, GOvalScaleModeFitCircle, TRIG_MAX_ANGLE * m / 60);
    graphics_fill_circle(ctx, p, m % 15 == 0 ? 2 : 1);
  }
  if (s_dep_stop != s_stop || s_dep_count == 0) { return; }
  // The wait for the next departure fills the ring in its colour.
  int first = -1;
  for (int i = 0; i < s_dep_count; i++) {
    if (s_deps[i].epoch >= now_s() - 30) { first = i; break; }
  }
  if (first >= 0) {
    int secs = s_deps[first].epoch - now_s();
    if (secs > 0 && secs < 3600) {
      graphics_context_set_fill_color(ctx, s_deps[first].colour);
      graphics_fill_radial(ctx, grect_inset(b, GEdgeInsets(3)), GOvalScaleModeFitCircle, 8, 0,
                           TRIG_MAX_ANGLE * secs / 3600);
    }
  }
  // One dot per departure in the next hour, later ones drawn first so the next is on top.
  for (int i = s_dep_count - 1; i >= 0; i--) {
    int secs = s_deps[i].epoch - now_s();
    if (secs < -30 || secs >= 3600) { continue; }
    if (secs < 0) { secs = 0; }
    GPoint p = gpoint_from_polar(mid, GOvalScaleModeFitCircle, TRIG_MAX_ANGLE * secs / 3600);
    int r = i == first ? 7 : 5;
    graphics_context_set_fill_color(ctx, BG);
    graphics_fill_circle(ctx, p, r + 2);
    graphics_context_set_fill_color(ctx, s_deps[i].colour);
    graphics_fill_circle(ctx, p, r);
    // Live times are solid dots; timetable times are rings.
    if (!s_deps[i].live) {
      graphics_context_set_fill_color(ctx, BG);
      graphics_fill_circle(ctx, p, r - 3);
    }
  }
}

static void live_mark(GContext *ctx, int x, int y, GColor c) {
  // Two small arcs like a signal: the time is from a vehicle's live position.
  graphics_context_set_stroke_color(ctx, c);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_arc(ctx, GRect(x - 5, y - 5, 10, 10), GOvalScaleModeFitCircle, DEG_TO_TRIGANGLE(0), DEG_TO_TRIGANGLE(90));
  graphics_draw_arc(ctx, GRect(x - 10, y - 10, 20, 20), GOvalScaleModeFitCircle, DEG_TO_TRIGANGLE(0), DEG_TO_TRIGANGLE(90));
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_circle(ctx, GPoint(x - 4, y + 4), 2);
}

static void stop_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, BG);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  draw_ring(ctx, b);
  int dy = s_stop_slide.value;

  if (s_stop_count == 0) {
    centered(ctx, s_status, s_g24b, 92, 80, MUTED);
    return;
  }
  Stop *st = &s_stops[s_stop];
  // Departure dots ride the ring (out to radius 114), so text stays inside radius 112.
  char eyebrow[48], short_eb[32], sub[32];
  snprintf(eyebrow, sizeof(eyebrow), "%d/%d \xc2\xb7 %s", s_stop + 1, s_stop_count, st->sub);
  snprintf(sub, sizeof(sub), "%s", st->sub);
  char *dot = strstr(sub, " \xc2\xb7");
  if (dot) { *dot = 0; }   // "60 m · Streetcar" -> "60 m" when the header is tight
  snprintf(short_eb, sizeof(short_eb), "%d/%d \xc2\xb7 %s", s_stop + 1, s_stop_count, sub);
  fit_center(ctx, eyebrow, s_g14b, NULL, short_eb, 28 + dy, 18, 0, 112, HINTS_NONE, ACCENT);
  fit_center(ctx, st->name, s_g18b, s_g14b, NULL, 44 + dy, 24, 0, 112, HINTS_ARROWS, INK);
  dy += 4;

  int first = -1;
  if (s_dep_stop == s_stop) {
    for (int i = 0; i < s_dep_count; i++) {
      if (s_deps[i].epoch >= now_s() - 30) { first = i; break; }
    }
  }
  if (first < 0) {
    const char *msg = s_dep_stop == s_stop ? (s_dep_count ? "No more departures" : s_status) : "Getting times...";
    centered(ctx, msg, s_g24b, 110 + dy, 60, MUTED);
    hints(ctx, s_stop > 0, s_stop + 1 < s_stop_count, true);
    return;
  }
  Dep *d = &s_deps[first];
  chip(ctx, d->route, d->colour, d->kind, s_route28, C, 102 + dy, 34);
  char to[40];
  snprintf(to, sizeof(to), "to %s", d->to);
  fit_center(ctx, to, s_g18b, s_g14b, NULL, 119 + dy, 22, 0, 112, HINTS_ALL, INK);

  int m = mins_until(d->epoch);
  if (m == 0) {
    centered(ctx, "Now", s_g28b, 148 + dy, 40, INK);
  } else if (m < 100) {
    char big[8];
    snprintf(big, sizeof(big), "%d", m);
    int bw = text_width(big, s_big);
    // Live minutes are white with the signal mark; timetable minutes are grey, like the Transit app.
    text(ctx, big, s_big, GRect(C - bw / 2 - 20, 130 + dy, bw + 40, 70), GTextAlignmentCenter, d->live ? INK : MUTED);
    text(ctx, "min", s_g18b, GRect(C + bw / 2 + 2, 172 + dy, 40, 22), GTextAlignmentLeft, MUTED);
    if (d->live) { live_mark(ctx, C - bw / 2 - 10, 180 + dy, ACCENT); }
    else { text(ctx, "sched", s_g14b, GRect(C - bw / 2 - 46, 172 + dy, 42, 18), GTextAlignmentRight, MUTED); }
  } else {
    char clk[8];
    fmt_clock(clk, sizeof(clk), d->epoch);
    centered(ctx, clk, s_g28b, 148 + dy, 40, INK);
  }

  // Then the next two, any route.
  char next[64] = "";
  int shown = 0;
  for (int i = first + 1; i < s_dep_count && shown < 2; i++) {
    char one[24];
    int mm = mins_until(s_deps[i].epoch);
    snprintf(one, sizeof(one), "%s%s %dm", shown ? " \xc2\xb7 " : "", s_deps[i].route, mm);
    strncat(next, one, sizeof(next) - strlen(next) - 1);
    shown++;
  }
  if (d->live && d->delay >= 2) {
    char late[32];
    snprintf(late, sizeof(late), "%d min late", d->delay);
    fit_center(ctx, late, s_g18b, s_g14b, NULL, 198 + dy, 22, 0, 112, HINTS_NONE, WARN);
  } else if (shown) {
    fit_center(ctx, next, s_g18b, s_g14b, NULL, 198 + dy, 22, 0, 112, HINTS_NONE, MUTED);
  }
  hints(ctx, s_stop > 0, s_stop + 1 < s_stop_count, true);
}

static void stop_move(int d) {
  if (s_stop + d < 0 || s_stop + d >= s_stop_count) { return; }
  s_stop += d;
  tween_start(&s_stop_slide, d * 40, 200);
  send_cmd(CMD_STOP, s_stop);
}

static void refresh_tick(void *data) {
  s_refresh = NULL;
  if (s_stop_count) { send_cmd(CMD_STOP, s_stop); }
  s_refresh = app_timer_register(REFRESH_MS, refresh_tick, NULL);
}

static void tick(struct tm *t, TimeUnits u) {
  theme_tick();
  if (s_stop_layer) { layer_mark_dirty(s_stop_layer); }
  clocks_dirty();
}

// ---------------------------------------------------------------- list screens
// Departures, places and trips share one round list: the band stays in the middle and rows
// scroll through it, like the system menus.

#define ROW_PITCH 46
#define BAND_Y 100
#define BAND_H 60
#define ROWS_Y 62
#define ROWS_H 136

typedef struct { char title[49]; char sub[49]; char route[7]; GColor colour; int kind; bool chip; } Row;

typedef struct {
  Window *win;
  Layer *base, *rows, *band, *top, *clock;
  int sel;
  Tween scroll;
  int (*count)(void);
  void (*row)(int i, Row *r);
  void (*head)(char *eyebrow, size_t en, char *title, size_t tn);
  const char *(*empty)(void);
  const char *footer;
  void (*select)(int i);
  void (*long_select)(int i);
  bool big;                    // larger text, for picking where to go at a glance
} List;

static List s_dep_list, s_place_list, s_trip_list;

static List *list_of(Layer *layer) { return *(List **)layer_get_data(layer); }

static void list_base_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, BG);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  char eyebrow[48], title[48];
  l->head(eyebrow, sizeof(eyebrow), title, sizeof(title));
  fit_center(ctx, eyebrow, s_g14b, NULL, NULL, 20, 18, 0, 122, HINTS_NONE, ACCENT);
  fit_center(ctx, title, s_g18b, s_g14b, NULL, 35, 24, 0, 122, HINTS_NONE, INK);
  if (l->count() == 0) {
    centered(ctx, l->empty(), s_g24b, 96, 80, MUTED);
    return;
  }
  if (l->footer) { fit_center(ctx, l->footer, s_g14, NULL, NULL, 206, 18, 0, 116, HINTS_ARROWS, MUTED); }
}

static int row_center(List *l, int i) {
  return BAND_Y + BAND_H / 2 + (i - l->sel) * ROW_PITCH + l->scroll.value;
}

static void row_line(Row *r, char *buf, size_t n) {
  if (r->chip && r->route[0]) { snprintf(buf, n, "%s  %s", r->route, r->title); }
  else { snprintf(buf, n, "%s", r->title); }
}

static void list_rows_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  int n = l->count();
  Row r;
  char line[64];
  for (int i = l->sel - 2; i <= l->sel + 2; i++) {
    if (i < 0 || i >= n || i == l->sel) { continue; }
    memset(&r, 0, sizeof(r));
    l->row(i, &r);
    row_line(&r, line, sizeof(line));
    int y = row_center(l, i) - ROWS_Y - (l->big ? 17 : 13);
    fit_center(ctx, line, l->big ? s_g24b : s_g18b, l->big ? s_g18b : NULL, NULL, y, l->big ? 30 : 24, ROWS_Y, 118,
               HINTS_ARROWS, MUTED);
  }
}

static void list_band_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  int n = l->count();
  if (n == 0) { return; }
  graphics_context_set_fill_color(ctx, BAND);
  graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);
  Row r;
  char line[64];
  for (int i = l->sel - 1; i <= l->sel + 1; i++) {
    if (i < 0 || i >= n) { continue; }
    memset(&r, 0, sizeof(r));
    l->row(i, &r);
    int cy = row_center(l, i) - BAND_Y;
    if (i != l->sel) {
      row_line(&r, line, sizeof(line));
      fit_center(ctx, line, l->big ? s_g24b : s_g18b, NULL, NULL, cy - (l->big ? 17 : 13), l->big ? 30 : 24,
                 BAND_Y, 118, HINTS_ARROWS, GColorWhite);
      continue;
    }
    int x = 30, w = W - 60;
    if (r.chip && (r.route[0] || r.kind == KIND_WALK)) {
      int cw = chip_width(r.route, r.kind, s_route20, 26);
      chip(ctx, r.route, r.colour, r.kind, s_route20, 34 + cw / 2, cy, 26);
      x = 34 + cw + 8;
      w = W - 26 - x;
    }
    int hints = l->select ? HINTS_ALL : HINTS_ARROWS;
    if (x > 30) {
      if (r.sub[0]) {
        fit_left(ctx, r.title, s_g18b, s_g14b, NULL, x, cy - 26, w, 24, BAND_Y, 118, hints, GColorWhite);
        fit_left(ctx, r.sub, s_g18, s_g14, NULL, x, cy - 4, w, 24, BAND_Y, 118, hints, GColorWhite);
      } else {
        fit_left(ctx, r.title, s_g24b, s_g18b, NULL, x, cy - 17, w, 30, BAND_Y, 118, hints, GColorWhite);
      }
    } else if (r.sub[0] && l->big) {
      // Big: the place name in 28 px, its address underneath.
      fit_center(ctx, r.title, s_g28b, s_g24b, NULL, cy - 31, 32, BAND_Y, 118, hints, GColorWhite);
      fit_center(ctx, r.sub, s_g18, s_g14, NULL, cy + 1, 24, BAND_Y, 118, hints, GColorWhite);
    } else if (r.sub[0]) {
      fit_center(ctx, r.title, s_g18b, s_g14b, NULL, cy - 26, 24, BAND_Y, 118, hints, GColorWhite);
      fit_center(ctx, r.sub, s_g18, s_g14, NULL, cy - 4, 24, BAND_Y, 118, hints, GColorWhite);
    } else {
      fit_center(ctx, r.title, s_g24b, s_g18b, NULL, cy - 17, 30, BAND_Y, 118, hints, GColorWhite);
    }
  }
}

static void list_top_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  GRect b = layer_get_bounds(layer);
  int n = l->count();
  bezel(ctx, b, FAINT, 6);
  if (n == 0) { return; }
  triangle(ctx, HINT_UP, true, l->sel > 0 ? INK : FAINT);
  triangle(ctx, HINT_DOWN, false, l->sel + 1 < n ? INK : FAINT);
  if (l->select) {
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_circle(ctx, HINT_SEL, 4);
  }
}

static void list_dirty(List *l) {
  if (l->base) {
    int n = l->count();
    if (l->sel >= n) { l->sel = n ? n - 1 : 0; }
    layer_mark_dirty(l->base);
  }
}

static void list_move(List *l, int d) {
  int n = l->count();
  if (l->sel + d < 0 || l->sel + d >= n) { return; }
  l->sel += d;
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
  l->clock = clock_add(w);
}

static void list_unload(Window *w) {
  List *l = window_get_user_data(w);
  if (l->scroll.anim) { animation_unschedule(l->scroll.anim); l->scroll.anim = NULL; }
  l->scroll.layer = NULL;
  l->scroll.value = 0;
  clock_remove(l->clock);
  l->clock = NULL;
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

static void list_open(List *l) {
  l->sel = 0;
  if (!window_stack_contains_window(l->win)) { window_stack_push(l->win, true); }
  else { list_dirty(l); }
}

// ---------------------------------------------------------------- departures list

static void show_places(void);

static int deps_count(void) { return s_dep_stop == s_stop ? s_dep_count + 1 : 0; }

static void deps_row(int i, Row *r) {
  if (i == s_dep_count) {
    snprintf(r->title, sizeof(r->title), "Plan a trip");
    snprintf(r->sub, sizeof(r->sub), "Home, work, places");
    return;
  }
  Dep *d = &s_deps[i];
  r->chip = true;
  r->colour = d->colour;
  r->kind = d->kind;
  snprintf(r->route, sizeof(r->route), "%s", d->route);
  snprintf(r->title, sizeof(r->title), "%s", d->to);
  int m = mins_until(d->epoch);
  char when[12];
  if (m == 0) { snprintf(when, sizeof(when), "now"); }
  else if (m < 60) { snprintf(when, sizeof(when), "%d min", m); }
  else { fmt_clock(when, sizeof(when), d->epoch); }
  char state[16];
  if (d->live && d->delay >= 2) { snprintf(state, sizeof(state), " live +%d", d->delay); }
  else { snprintf(state, sizeof(state), "%s", d->live ? " live" : " sched"); }
  if (d->sub[0]) { snprintf(r->sub, sizeof(r->sub), "%s%s \xc2\xb7 %s", when, state, d->sub); }
  else { snprintf(r->sub, sizeof(r->sub), "%s%s", when, state); }
}

static void deps_head(char *e, size_t en, char *t, size_t tn) {
  snprintf(e, en, "DEPARTURES");
  snprintf(t, tn, "%s", s_stop_count ? s_stops[s_stop].name : "");
}

static const char *deps_empty(void) { return "Getting times..."; }

static char s_dep_footer[48] = "Select: buzz 2 min before";

static void remind(Dep *d) {
  int32_t at = d->epoch - REMIND_BEFORE_S;
  if (at <= now_s() + 30) {
    snprintf(s_dep_footer, sizeof(s_dep_footer), "Leaving too soon to remind you");
    vibes_short_pulse();
    list_dirty(&s_dep_list);
    return;
  }
  wakeup_cancel_all();
  WakeupId id = wakeup_schedule(at, 0, false);
  if (id < 0) { snprintf(s_dep_footer, sizeof(s_dep_footer), "Couldn't set a reminder"); }
  else {
    char clk[8];
    fmt_clock(clk, sizeof(clk), at);
    snprintf(s_dep_footer, sizeof(s_dep_footer), "Buzzing at %s for the %s", clk, d->route);
    vibes_double_pulse();
  }
  list_dirty(&s_dep_list);
}

static void deps_select(int i) {
  if (i == s_dep_count) { show_places(); return; }
  remind(&s_deps[i]);
}

// ---------------------------------------------------------------- places list

static void dictation_done(DictationSession *s, DictationSessionStatus st, char *t, void *ctx) {
  if (st == DictationSessionStatusSuccess && t && t[0]) {
    snprintf(s_place_status, sizeof(s_place_status), "Searching for %s...", t);
    s_place_count = 0;
    list_dirty(&s_place_list);
    send_text(CMD_SPOKEN, t);
  }
}

static int places_count(void) { return s_place_count + (s_place_results ? 0 : 1); }
static int place_index(int i) { return s_place_results ? i : i - 1; }

static void places_row(int i, Row *r) {
  int k = place_index(i);
  if (k < 0) {
    snprintf(r->title, sizeof(r->title), "Say a place");
    snprintf(r->sub, sizeof(r->sub), "Address, station or shop");
    return;
  }
  snprintf(r->title, sizeof(r->title), "%s", s_places[k].title);
  snprintf(r->sub, sizeof(r->sub), "%s", s_places[k].sub);
}

static void places_head(char *e, size_t en, char *t, size_t tn) {
  snprintf(e, en, s_place_results ? "RESULTS" : "GO TO");
  snprintf(t, tn, s_place_results ? "Pick one" : "Where to?");
}

static const char *places_empty(void) { return s_place_status; }

static void show_trips(void);

static void places_select(int i) {
  int k = place_index(i);
  if (k < 0) {
    if (!s_dictation) { s_dictation = dictation_session_create(128, dictation_done, NULL); }
    if (s_dictation) { dictation_session_start(s_dictation); }
    else {
      snprintf(s_place_status, sizeof(s_place_status), "No microphone here");
      vibes_short_pulse();
    }
    return;
  }
  snprintf(s_place_name, sizeof(s_place_name), "%s", s_places[k].title);
  s_trip_count = 0;
  snprintf(s_trip_status, sizeof(s_trip_status), "Planning...");
  send_cmd(CMD_GO, k);
  show_trips();
}

static void show_places(void) {
  s_place_results = false;
  s_place_count = 0;
  snprintf(s_place_status, sizeof(s_place_status), "Loading places...");
  send_cmd(CMD_PLACES, 0);
  list_open(&s_place_list);
}

// ---------------------------------------------------------------- trips list

static int trips_count(void) { return s_trip_count; }

static void trips_row(int i, Row *r) {
  Trip *t = &s_trips[i];
  snprintf(r->title, sizeof(r->title), "%s", t->title);
  int m = mins_until(t->board);
  if (m > 0 && m < 60) { snprintf(r->sub, sizeof(r->sub), "%s \xc2\xb7 go in %d", t->sub, m); }
  else { snprintf(r->sub, sizeof(r->sub), "%s", t->sub); }
}

static void trips_head(char *e, size_t en, char *t, size_t tn) {
  snprintf(e, en, "TRIPS TO");
  snprintf(t, tn, "%s", s_place_name);
}

static const char *trips_empty(void) { return s_trip_status; }

static void show_steps(void);
static void trips_select(int i) {
  s_trip = i;
  s_step_count = 0;
  s_step = 0;
  s_auto_step = 0;
  s_warned_step = -1;
  s_stops_left = -1;
  s_gps[0] = 0;
  s_last_phone = now_s();
  send_cmd(CMD_TRIP, i);
  show_steps();
}

static void show_trips(void) { list_open(&s_trip_list); }

// ---------------------------------------------------------------- trip steps

static Window *s_step_win;
static Layer *s_step_layer;
static Tween s_step_slide;

// The alert band over a step's details (at the stop, get off next...).
static void banner(GContext *ctx) {
  GColor bg = s_banner_alert == ALERT_GET_OFF_NEXT ? GColorChromeYellow : ACCENT;
  graphics_context_set_fill_color(ctx, bg);
  graphics_fill_rect(ctx, GRect(46, 146, 162, 48), 8, GCornersAll);
  fit_two(ctx, s_banner, s_g18b, s_g14b, GRect(46, 146, 162, 48), is_light(bg) ? GColorBlack : GColorWhite);
}

// A countdown in the big digits: "4:32" under ten minutes, "14 min" above, "NOW" at zero.
static void big_countdown(GContext *ctx, int secs, int y, GColor c, bool live) {
  char n[12];
  const char *unit = NULL;
  if (secs <= 0) {
    centered(ctx, "NOW", s_g28b, y + 18, 34, c);
    return;
  }
  if (secs < 600) { snprintf(n, sizeof(n), "%d:%02d", secs / 60, secs % 60); }
  else if (secs < 6000) { snprintf(n, sizeof(n), "%d", (secs + 30) / 60); unit = "min"; }
  else { fmt_clock(n, sizeof(n), now_s() + secs); }
  int bw = text_width(n, s_big), uw = unit ? text_width(unit, s_g24b) + 4 : 0;
  int mark = live ? 22 : 0;
  int x = C - (bw + uw + mark) / 2;
  if (live) { live_mark(ctx, x + 8, y + 52, ACCENT); }
  text(ctx, n, s_big, GRect(x + mark, y, bw + 4, 70), GTextAlignmentLeft, c);
  if (unit) { text(ctx, unit, s_g24b, GRect(x + mark + bw + 4, y + 30, uw + 4, 30), GTextAlignmentLeft, c); }
}

static void step_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, BG);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  bezel(ctx, b, FAINT, 10);
  if (s_step_count == 0) {
    centered(ctx, "Loading steps...", s_g24b, 110, 40, MUTED);
    return;
  }
  // Progress round the bezel.
  if (s_step_count > 1) {
    graphics_context_set_fill_color(ctx, ACCENT);
    graphics_fill_radial(ctx, b, GOvalScaleModeFitCircle, 10, 0,
                         TRIG_MAX_ANGLE * s_step / (s_step_count - 1));
  }
  Step *s = &s_steps[s_step];
  int dy = s_step_slide.value;
  char eyebrow[32];
  bool phone_quiet = now_s() - s_last_phone > PHONE_QUIET_S;
  int peek = s_peek_until - now_s();
  if (s_step != s_auto_step && peek > 0) {
    // Looking at another step by hand: says when it goes back to the one you're on.
    snprintf(eyebrow, sizeof(eyebrow), "%d/%d \xc2\xb7 BACK IN %ds", s_step + 1, s_step_count, peek);
  } else if (s_following && !phone_quiet) {
    snprintf(eyebrow, sizeof(eyebrow), "%d/%d \xc2\xb7 %s", s_step + 1, s_step_count, s_gps[0] ? s_gps : "FOLLOWING");
  } else if (phone_quiet && s_step_count > 1) {
    // Nothing from the phone: the watch is going by the timetable alone.
    snprintf(eyebrow, sizeof(eyebrow), "%d/%d \xc2\xb7 BY CLOCK", s_step + 1, s_step_count);
  } else {
    snprintf(eyebrow, sizeof(eyebrow), "STEP %d/%d", s_step + 1, s_step_count);
  }
  centered(ctx, eyebrow, s_g14b, 26 + dy, 18, ACCENT);

  Step *nx = s_step + 1 < s_step_count ? &s_steps[s_step + 1] : NULL;
  bool current = s_step == s_auto_step;
  int32_t now = now_s();
  if (s->role == ROLE_WALK && nx && nx->role == ROLE_BOARD && nx->epoch > now - 60) {
    // Walking to the stop: how long until the ride leaves, big, in green if the walk fits,
    // yellow if it's tight and red if you'd have to run.
    int secs = nx->epoch - now;
    int need = current && s_walk_left >= 0 ? s_walk_left : (s->end > s->epoch ? (int)(s->end - s->epoch) : 0);
    int slack = secs - need;
    GColor c = slack >= 120 ? GOOD : slack >= 0 ? WARN : LATE;
    big_countdown(ctx, secs, 40 + dy, c, false);
    char cap[32];
    snprintf(cap, sizeof(cap), secs > 0 ? "to make the %s" : "%s is leaving", nx->route[0] ? nx->route : "ride");
    centered(ctx, cap, s_g18b, 112 + dy, 22, c);
    if (s_banner[0]) { banner(ctx); }
    else {
      text(ctx, s->title, s_g24b, GRect(40, 136 + dy, W - 80, 30), GTextAlignmentCenter, INK);
      text(ctx, s->sub, s_g18, GRect(48, 166 + dy, W - 96, 44), GTextAlignmentCenter, MUTED);
    }
  } else if (s->role == ROLE_BOARD && s->epoch > now - 60) {
    // At the stop: time to departure is the biggest thing on the screen.
    chip(ctx, s->route, s->colour, s->kind, s_route20, C, 56 + dy, 26);
    big_countdown(ctx, s->epoch - now, 66 + dy, s->live ? INK : MUTED, s->live);
    if (s_banner[0]) { banner(ctx); }
    else {
      text(ctx, s->title, s_g18b, GRect(40, 138 + dy, W - 80, 42), GTextAlignmentCenter, INK);
    }
    // "Board at Union Stn · Platform 5": the stop on one line, the platform on the bottom one.
    char where[49];
    snprintf(where, sizeof(where), "%s", s->sub);
    char *plat = strstr(where, " \xc2\xb7 Platform ");
    if (plat) { *plat = 0; plat += strlen(" \xc2\xb7 Platform "); }
    if (!s_banner[0]) { text(ctx, where, s_g18, GRect(44, 180 + dy, W - 88, 22), GTextAlignmentCenter, MUTED); }
    char when[40], clk[8];
    fmt_clock(clk, sizeof(clk), s->epoch);
    if (plat) { snprintf(when, sizeof(when), "%s \xc2\xb7 Platform %s", clk, plat); }
    else { snprintf(when, sizeof(when), s->live ? "leaves %s" : "leaves %s \xc2\xb7 sched", clk); }
    if (s->live && s->delay >= 2) {
      char late[16];
      snprintf(late, sizeof(late), " \xc2\xb7 +%d", s->delay);
      strncat(when, late, sizeof(when) - strlen(when) - 1);
    }
    centered(ctx, when, s_g14b, 210 + dy, 18, s->live ? INK : MUTED);
  } else if (s->role == ROLE_ALIGHT && current && s_stops_left > 0 &&
             now - s_last_phone <= PHONE_QUIET_S) {
    // On the ride: stops left, big; yellow when yours is next.
    chip(ctx, s->route, s->colour, s->kind, s_route20, C, 56 + dy, 26);
    char n[8];
    snprintf(n, sizeof(n), "%d", s_stops_left);
    GColor c = s_stops_left == 1 ? WARN : INK;
    int bw = text_width(n, s_big);
    text(ctx, n, s_big, GRect(C - bw / 2 - 20, 58 + dy, bw + 40, 70), GTextAlignmentCenter, c);
    centered(ctx, s_stops_left == 1 ? "next stop is yours" : "stops left", s_g18b, 126 + dy, 22, c);
    if (s_banner[0]) { banner(ctx); }
    else { text(ctx, s->title, s_g24b, GRect(40, 152 + dy, W - 80, 56), GTextAlignmentCenter, INK); }
    char when[24], clk[8];
    fmt_clock(clk, sizeof(clk), s->epoch);
    snprintf(when, sizeof(when), "arrive %s", clk);
    centered(ctx, when, s_g14b, 210 + dy, 18, MUTED);
  } else {
    if (s->kind == KIND_ARRIVE) {
      graphics_context_set_fill_color(ctx, s->colour);
      graphics_fill_circle(ctx, GPoint(C, 70 + dy), 16);
      graphics_context_set_fill_color(ctx, BG);
      graphics_fill_circle(ctx, GPoint(C, 70 + dy), 6);
    } else {
      chip(ctx, s->route, s->kind == KIND_WALK ? GColorLightGray : s->colour, s->kind, s_route28, C, 70 + dy, 34);
    }
    text(ctx, s->title, s_g24b, GRect(36, 90 + dy, W - 72, 60), GTextAlignmentCenter, INK);
    if (s_banner[0]) {
      banner(ctx);
    } else if (s->role == ROLE_ALIGHT && s_step == s_auto_step && s_stops_left > 0 && !phone_quiet) {
      // On the ride: the live count of stops until yours.
      char left[32];
      if (s_stops_left == 1) { snprintf(left, sizeof(left), "Next stop is yours"); }
      else { snprintf(left, sizeof(left), "%d stops left", s_stops_left); }
      text(ctx, left, s_g24b, GRect(46, 150 + dy, 164, 44), GTextAlignmentCenter, s_stops_left == 1 ? WARN : ACCENT);
    } else {
      text(ctx, s->sub, s_g18, GRect(46, 148 + dy, 164, 44), GTextAlignmentCenter, MUTED);
    }

    char clk[8], when[32];
    fmt_clock(clk, sizeof(clk), s->epoch);
    int m = mins_until(s->epoch);
    if (s->kind == KIND_ARRIVE || s->kind == KIND_WALK || m == 0 || m >= 60) { snprintf(when, sizeof(when), "%s", clk); }
    else { snprintf(when, sizeof(when), "%s \xc2\xb7 in %d min", clk, m); }
    if (s->live && s->delay >= 2) {
      char late[16];
      snprintf(late, sizeof(late), " \xc2\xb7 +%d", s->delay);
      strncat(when, late, sizeof(when) - strlen(when) - 1);
    }
    // The line and its live mark (22 px) share the width the circle has down here.
    int mark = s->live ? 22 : 0;
    int room = 2 * fit_half(200 + dy, 218 + dy, 114, HINTS_NONE) - mark;
    if (text_width(when, s_g18b) > room) { fit_replace(when, " in ", " ", false); }      // "05:03 · 14 min · +2"
    if (text_width(when, s_g18b) > room) { fit_replace(when, " min", "m", false); }      // "05:03 · 14m · +2"
    GFont wf = text_width(when, s_g18b) <= room ? s_g18b : s_g14b;
    int ww = text_width(when, wf);
    if (ww > room) { ww = room; }
    int x0 = C - (ww + mark) / 2;
    GColor wc = s->live || s->kind == KIND_WALK || s->kind == KIND_ARRIVE ? INK : MUTED;
    text(ctx, when, wf, GRect(x0 + mark, 196 + dy + (wf == s_g18b ? 0 : 3), ww + 2, 24), GTextAlignmentLeft, wc);
    // A ride step tracked live gets the signal mark; one still on the timetable says so.
    if (s->live) { live_mark(ctx, x0 + 10, 212 + dy, ACCENT); }
    else if (s->kind != KIND_WALK && s->kind != KIND_ARRIVE) { centered(ctx, "sched", s_g14, 216 + dy, 18, MUTED); }

  }
  hints(ctx, s_step > 0, s_step + 1 < s_step_count, false);
}

static void peek_end(void *data) {
  s_peek_timer = NULL;
  s_peek_until = 0;
  if (s_step != s_auto_step) {
    int d = s_auto_step > s_step ? 1 : -1;
    s_step = s_auto_step;
    tween_start(&s_step_slide, d * 30, 180);
  }
}
static void peek_cancel(void) {
  if (s_peek_timer) { app_timer_cancel(s_peek_timer); s_peek_timer = NULL; }
  s_peek_until = 0;
}

static void step_move(int d) {
  if (s_step + d < 0 || s_step + d >= s_step_count) { return; }
  s_step += d;
  tween_start(&s_step_slide, d * 30, 180);
  // Back on the current step by hand, or 30 s after the last press, it snaps back.
  peek_cancel();
  if (s_step != s_auto_step) {
    s_peek_until = now_s() + PEEK_S;
    s_peek_timer = app_timer_register(PEEK_S * 1000, peek_end, NULL);
  }
}

// Once a second while the steps are open: the countdowns and the peek timer.
static void sec_tick(void *data) {
  s_sec_timer = app_timer_register(1000, sec_tick, NULL);
  if (!s_step_layer || s_step_count == 0) { return; }
  Step *s = &s_steps[s_step];
  Step *nx = s_step + 1 < s_step_count ? &s_steps[s_step + 1] : NULL;
  int32_t now = now_s();
  bool counting = (s->role == ROLE_BOARD && s->epoch - now < 660 && s->epoch > now - 70) ||
                  (s->role == ROLE_WALK && nx && nx->role == ROLE_BOARD && nx->epoch - now < 660 && nx->epoch > now - 70);
  if (counting || s_peek_until) { layer_mark_dirty(s_step_layer); }
}
static void step_up(ClickRecognizerRef r, void *c) { step_move(-1); }
static void step_down(ClickRecognizerRef r, void *c) { step_move(1); }
static void step_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, step_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, step_down);
}

static AppTimer *s_step_timer;
static void clock_follow(void);
static void step_tick(void *data) {
  s_step_timer = app_timer_register(STEP_TICK_MS, step_tick, NULL);
  // Live times every 30 s; the timetable check every 15 s in case the phone has gone quiet.
  static int n;
  if (++n % 2 == 0) { send_cmd(CMD_TRIP, s_trip); }
  clock_follow();
}

static void step_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_step_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_step_layer, step_update);
  layer_add_child(root, s_step_layer);
  s_step_clock = clock_add(w);
  s_step_slide.layer = s_step_layer;
#ifndef DEMO
  s_step_timer = app_timer_register(STEP_TICK_MS, step_tick, NULL);
#endif
  s_sec_timer = app_timer_register(1000, sec_tick, NULL);
}
static void step_unload(Window *w) {
  if (s_step_timer) { app_timer_cancel(s_step_timer); s_step_timer = NULL; }
  if (s_sec_timer) { app_timer_cancel(s_sec_timer); s_sec_timer = NULL; }
  peek_cancel();
  // Leaving the steps stops the phone's precise GPS.
  if (s_following) { send_cmd(CMD_TRIP_END, 0); s_following = false; }
  s_banner[0] = 0;
  if (s_step_slide.anim) { animation_unschedule(s_step_slide.anim); s_step_slide.anim = NULL; }
  s_step_slide.layer = NULL;
  clock_remove(s_step_clock);
  s_step_clock = NULL;
  layer_destroy(s_step_layer);
  s_step_layer = NULL;
}

static void show_steps(void) {
  if (!window_stack_contains_window(s_step_win)) { window_stack_push(s_step_win, true); }
  else if (s_step_layer) { layer_mark_dirty(s_step_layer); }
}

// ---------------------------------------------------------------- stop window

static void stop_up(ClickRecognizerRef r, void *c) { stop_move(-1); }
static void stop_down(ClickRecognizerRef r, void *c) { stop_move(1); }
static void stop_select(ClickRecognizerRef r, void *c) {
  if (s_stop_count) { list_open(&s_dep_list); send_cmd(CMD_STOP, s_stop); }
  else { send_cmd(CMD_REFRESH, 0); }
}
static void stop_long(ClickRecognizerRef r, void *c) { show_places(); }
static void stop_up_long(ClickRecognizerRef r, void *c) {
  snprintf(s_status, sizeof(s_status), "Finding stops near you...");
  s_stop_count = 0;
  s_stop = 0;
  s_dep_stop = -1;
  layer_mark_dirty(s_stop_layer);
  send_cmd(CMD_REFRESH, 0);
}

static void stop_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, stop_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, stop_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, stop_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 600, stop_long, NULL);
  window_long_click_subscribe(BUTTON_ID_UP, 600, stop_up_long, NULL);
}

static void stop_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_stop_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_stop_layer, stop_update);
  layer_add_child(root, s_stop_layer);
  s_stop_clock = clock_add_at(w, true);
  s_stop_slide.layer = s_stop_layer;
}
static void stop_unload(Window *w) {
  s_stop_slide.layer = NULL;
  clock_remove(s_stop_clock);
  s_stop_clock = NULL;
  layer_destroy(s_stop_layer);
  s_stop_layer = NULL;
}

// ---------------------------------------------------------------- messages

static void send_cmd(int cmd, int arg) {
#ifndef DEMO
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) { return; }
  dict_write_int32(it, MESSAGE_KEY_Cmd, cmd);
  dict_write_int32(it, MESSAGE_KEY_Arg, arg);
  app_message_outbox_send();
#endif
}

static void send_text(int cmd, const char *t) {
#ifndef DEMO
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) { return; }
  dict_write_int32(it, MESSAGE_KEY_Cmd, cmd);
  dict_write_int32(it, MESSAGE_KEY_Arg, 0);
  dict_write_cstring(it, MESSAGE_KEY_Text, t);
  app_message_outbox_send();
#endif
}

static int geti(DictionaryIterator *it, uint32_t key, int def) {
  Tuple *t = dict_find(it, key);
  return t ? (int)t->value->int32 : def;
}
static void get_str(DictionaryIterator *it, uint32_t key, char *buf, size_t n) {
  Tuple *t = dict_find(it, key);
  snprintf(buf, n, "%s", t ? t->value->cstring : "");
}
static GColor get_colour(DictionaryIterator *it) {
  int c = geti(it, MESSAGE_KEY_Color, 0x5555AA);
  return GColorFromHEX(c < 0 ? 0x5555AA : c);
}

static void banner_clear(void *data) {
  s_banner_timer = NULL;
  s_banner[0] = 0;
  if (s_step_layer) { layer_mark_dirty(s_step_layer); }
}

static void show_alert(int alert, const char *msg) {
  snprintf(s_banner, sizeof(s_banner), "%s", msg);
  s_banner_alert = alert;
  if (s_banner_timer) { app_timer_cancel(s_banner_timer); }
  s_banner_timer = app_timer_register(alert == ALERT_GET_OFF_NEXT ? 60000 : 15000, banner_clear, NULL);
  light_enable_interaction();
  if (alert == ALERT_GET_OFF_NEXT || alert == ALERT_ARRIVED) {
    static const uint32_t segs[] = { 500, 150, 500, 150, 500 };
    vibes_enqueue_custom_pattern((VibePattern){ .durations = segs, .num_segments = 5 });
  } else if (alert == ALERT_AT_STOP) {
    vibes_double_pulse();
  } else {
    vibes_short_pulse();
  }
  if (window_stack_get_top_window() != s_step_win) { window_stack_push(s_step_win, true); }
}

static void on_progress(int step, int alert, const char *msg, int left, const char *gps, int walk) {
  s_last_phone = now_s();
  s_walk_left = walk;
  s_following = alert != ALERT_ARRIVED;
  s_stops_left = left;
  snprintf(s_gps, sizeof(s_gps), "%s", gps);
  // Never step back behind what the watch's own clock already moved to.
  if (step >= 0 && step < s_step_count && step >= s_auto_step) {
    // A quiet update leaves a step you're peeking at alone; an alert brings you back.
    if (s_step == s_auto_step || !s_peek_until || alert != ALERT_NONE) { s_step = step; }
    s_auto_step = step;
  }
  if (alert == ALERT_NONE) { return; }
  peek_cancel();
  s_step = s_auto_step;
  if (alert == ALERT_GET_OFF_NEXT) { s_warned_step = step; }
  show_alert(alert, msg);
}

// The phone has gone quiet (asleep, out of range, app closed): move along by the timetable,
// with the same buzzes, and tell the phone where we got to when it's back.
static void peek_cancel(void);
static void clock_advance(int to, int alert, const char *msg) {
  peek_cancel();
  s_auto_step = to;
  s_step = to;
  send_cmd(CMD_AT_STEP, to);
  show_alert(alert, msg);
}

static void clock_follow(void) {
  if (s_step_count < 2 || s_auto_step >= s_step_count - 1) { return; }
  if (now_s() - s_last_phone <= PHONE_QUIET_S) { return; }
  int32_t now = now_s();
  Step *s = &s_steps[s_auto_step], *nx = &s_steps[s_auto_step + 1];
  char msg[61];
  if (s->role == ROLE_WALK && nx->role == ROLE_BOARD && now >= nx->epoch - 120) {
    int m = (nx->epoch - now) / 60;
    const char *r = nx->route[0] ? nx->route : "Ride";
    if (m > 0) { snprintf(msg, sizeof(msg), "%s leaves in %d min", r, m); }
    else { snprintf(msg, sizeof(msg), "%s leaves now", r); }
    clock_advance(s_auto_step + 1, ALERT_AT_STOP, msg);
  } else if (s->role == ROLE_WALK && nx->role == ROLE_ARRIVE && now >= nx->epoch) {
    clock_advance(s_auto_step + 1, ALERT_ARRIVED, "You should be there");
  } else if (s->role == ROLE_BOARD && now > s->epoch + 90) {
    snprintf(msg, sizeof(msg), "On board? %s", nx->title);
    clock_advance(s_auto_step + 1, ALERT_ON_BOARD, msg);
  } else if (s->role == ROLE_ALIGHT && now > s->epoch + 60) {
    clock_advance(s_auto_step + 1, nx->role == ROLE_ARRIVE ? ALERT_ARRIVED : ALERT_OFF, nx->title);
  } else if (s->role == ROLE_ALIGHT && s_warned_step != s_auto_step && now >= s->epoch - 120) {
    s_warned_step = s_auto_step;
    peek_cancel();
    s_step = s_auto_step;
    // "Get off at Queen" -> "Get off next: Queen"
    const char *at = strncmp(s->title, "Get off at ", 11) == 0 ? s->title + 11 : s->title;
    snprintf(msg, sizeof(msg), "Get off next: %s", at);
    show_alert(ALERT_GET_OFF_NEXT, msg);
  }
  if (s_step_layer) { layer_mark_dirty(s_step_layer); }
}

static void dirty_all(void) {
  if (s_stop_layer) { layer_mark_dirty(s_stop_layer); }
  list_dirty(&s_dep_list);
  list_dirty(&s_place_list);
  list_dirty(&s_trip_list);
  if (s_step_layer) { layer_mark_dirty(s_step_layer); }
}

static void inbox(DictionaryIterator *it, void *ctx) {
  theme_received(it);
  int type = geti(it, MESSAGE_KEY_Type, 0);
  int i = geti(it, MESSAGE_KEY_Index, 0), n = geti(it, MESSAGE_KEY_Count, 0);
  switch (type) {
    case TYPE_STATUS: {
      int screen = geti(it, MESSAGE_KEY_Arg, 0);
      if (screen == SCREEN_PLACES) { get_str(it, MESSAGE_KEY_Text, s_place_status, sizeof(s_place_status)); s_place_count = 0; }
      else if (screen == SCREEN_TRIPS) { get_str(it, MESSAGE_KEY_Text, s_trip_status, sizeof(s_trip_status)); s_trip_count = 0; }
      else { get_str(it, MESSAGE_KEY_Text, s_status, sizeof(s_status)); }
      break;
    }
    case TYPE_STOP:
      if (i >= MAX_STOPS) { break; }
      if (i == 0) { s_stop = 0; s_dep_stop = -1; }
      get_str(it, MESSAGE_KEY_Text, s_stops[i].name, sizeof(s_stops[i].name));
      get_str(it, MESSAGE_KEY_Sub, s_stops[i].sub, sizeof(s_stops[i].sub));
      s_stop_count = n < MAX_STOPS ? n : MAX_STOPS;
      break;
    case TYPE_DEP: {
      int stop = geti(it, MESSAGE_KEY_Arg, 0);
      if (stop != s_stop) { break; }
      s_dep_stop = stop;
      if (n == 0) { s_dep_count = 0; get_str(it, MESSAGE_KEY_Text, s_status, sizeof(s_status)); break; }
      if (i >= MAX_DEPS) { break; }
      Dep *d = &s_deps[i];
      get_str(it, MESSAGE_KEY_Route, d->route, sizeof(d->route));
      get_str(it, MESSAGE_KEY_Text, d->to, sizeof(d->to));
      get_str(it, MESSAGE_KEY_Sub, d->sub, sizeof(d->sub));
      d->epoch = geti(it, MESSAGE_KEY_Epoch, 0);
      d->live = geti(it, MESSAGE_KEY_Live, 0) != 0;
      d->delay = geti(it, MESSAGE_KEY_Delay, 0);
      d->kind = geti(it, MESSAGE_KEY_Kind, KIND_BUS);
      d->colour = get_colour(it);
      // The list grows as rows arrive and is cut to the new length on the first row.
      s_dep_count = i == 0 ? 1 : (i + 1 > s_dep_count ? i + 1 : s_dep_count);
      break;
    }
    case TYPE_PLACE:
      if (i >= MAX_PLACES) { break; }
      s_place_results = geti(it, MESSAGE_KEY_Arg, 0) != 0;
      get_str(it, MESSAGE_KEY_Text, s_places[i].title, sizeof(s_places[i].title));
      get_str(it, MESSAGE_KEY_Sub, s_places[i].sub, sizeof(s_places[i].sub));
      s_place_count = i + 1;
      break;
    case TYPE_TRIP:
      if (i >= MAX_TRIPS) { break; }
      get_str(it, MESSAGE_KEY_Text, s_trips[i].title, sizeof(s_trips[i].title));
      get_str(it, MESSAGE_KEY_Sub, s_trips[i].sub, sizeof(s_trips[i].sub));
      s_trips[i].board = geti(it, MESSAGE_KEY_Epoch, 0);
      s_trips[i].end = geti(it, MESSAGE_KEY_End, 0);
      s_trip_count = i + 1;
      break;
    case TYPE_PROGRESS: {
      char msg[61];
      get_str(it, MESSAGE_KEY_Text, msg, sizeof(msg));
      char gps[20];
      get_str(it, MESSAGE_KEY_Sub, gps, sizeof(gps));
      on_progress(i, geti(it, MESSAGE_KEY_Arg, 0), msg, geti(it, MESSAGE_KEY_Count, -1), gps,
                  geti(it, MESSAGE_KEY_WalkLeft, -1));
      break;
    }
    case TYPE_STEP:
      if (i >= MAX_STEPS) { break; }
      get_str(it, MESSAGE_KEY_Route, s_steps[i].route, sizeof(s_steps[i].route));
      get_str(it, MESSAGE_KEY_Text, s_steps[i].title, sizeof(s_steps[i].title));
      get_str(it, MESSAGE_KEY_Sub, s_steps[i].sub, sizeof(s_steps[i].sub));
      s_steps[i].epoch = geti(it, MESSAGE_KEY_Epoch, 0);
      s_steps[i].kind = geti(it, MESSAGE_KEY_Kind, KIND_WALK);
      s_steps[i].colour = get_colour(it);
      s_steps[i].live = geti(it, MESSAGE_KEY_Live, 0) != 0;
      s_steps[i].delay = geti(it, MESSAGE_KEY_Delay, 0);
      s_steps[i].role = geti(it, MESSAGE_KEY_Arg, ROLE_WALK);
      s_steps[i].end = geti(it, MESSAGE_KEY_End, 0);
      s_step_count = i + 1;
      break;
  }
  (void)n;
  dirty_all();
}

// ---------------------------------------------------------------- demo data (screenshots)

#ifdef DEMO
static void demo_dep(int i, const char *route, const char *to, int mins, bool live, int colour, int kind) {
  Dep *d = &s_deps[i];
  snprintf(d->route, sizeof(d->route), "%s", route);
  snprintf(d->to, sizeof(d->to), "%s", to);
  d->epoch = now_s() + mins * 60 + 10;
  d->live = live;
  d->colour = GColorFromHEX(colour);
  d->kind = kind;
}
static void demo_step(int i, int kind, const char *route, int colour, const char *title, const char *sub, int mins) {
  Step *s = &s_steps[i];
  s->kind = kind;
  snprintf(s->route, sizeof(s->route), "%s", route);
  snprintf(s->title, sizeof(s->title), "%s", title);
  snprintf(s->sub, sizeof(s->sub), "%s", sub);
  s->colour = GColorFromHEX(colour);
  s->epoch = now_s() + mins * 60 + 10;
  s->role = kind == KIND_WALK ? ROLE_WALK : kind == KIND_ARRIVE ? ROLE_ARRIVE :
            strncmp(title, "Get off", 7) == 0 ? ROLE_ALIGHT : ROLE_BOARD;
}
static void demo_fill(void) {
  const char *names[] = { "Spadina Ave / King St W", "St Andrew", "King St W / Peter St", "Union Station GO" };
  const char *subs[] = { "60 m \xc2\xb7 Streetcar", "450 m \xc2\xb7 Subway", "300 m \xc2\xb7 Streetcar", "900 m \xc2\xb7 Train" };
  for (int i = 0; i < 4; i++) {
    snprintf(s_stops[i].name, sizeof(s_stops[i].name), "%s", names[i]);
    snprintf(s_stops[i].sub, sizeof(s_stops[i].sub), "%s", subs[i]);
  }
  s_stop_count = 4;
  s_stop = 0;
  s_dep_stop = 0;
  demo_dep(0, "504", "Broadview Stn", 4, true, 0xFF0000, KIND_STREETCAR);
  demo_dep(1, "510", "Union Stn", 7, true, 0xFF0000, KIND_STREETCAR);
  demo_dep(2, "504", "Dundas West Stn", 11, true, 0xFF0000, KIND_STREETCAR);
  demo_dep(3, "510", "Spadina Stn", 16, false, 0xFF0000, KIND_STREETCAR);
  snprintf(s_deps[0].sub, sizeof(s_deps[0].sub), "Eastbound");
  demo_dep(4, "504", "Broadview Stn", 23, true, 0xFF0000, KIND_STREETCAR);
  demo_dep(5, "504", "Dundas West Stn", 34, false, 0xFF0000, KIND_STREETCAR);
  demo_dep(6, "510", "Union Stn", 47, false, 0xFF0000, KIND_STREETCAR);
  s_dep_count = 7;
  const char *pt[] = { "Home", "Work", "Yorkdale", "Pearson Airport" };
  const char *ps[] = { "Queen St E / Logan Ave", "100 King St W", "Recent", "Recent" };
  for (int i = 0; i < 4; i++) {
    snprintf(s_places[i].title, sizeof(s_places[i].title), "%s", pt[i]);
    snprintf(s_places[i].sub, sizeof(s_places[i].sub), "%s", ps[i]);
  }
  s_place_count = 4;
  snprintf(s_place_name, sizeof(s_place_name), "Work");
  const char *tt[] = { "510 \xe2\x80\xba L1", "504 \xe2\x80\xba L1", "Walk" };
  const char *ts[] = { "9:02\xe2\x80\x93" "9:24 \xc2\xb7 22 min", "9:04\xe2\x80\x93" "9:29 \xc2\xb7 25 min", "34 min \xc2\xb7 2.6 km" };
  for (int i = 0; i < 3; i++) {
    snprintf(s_trips[i].title, sizeof(s_trips[i].title), "%s", tt[i]);
    snprintf(s_trips[i].sub, sizeof(s_trips[i].sub), "%s", ts[i]);
    s_trips[i].board = now_s() + (i + 1) * 180;
  }
  s_trip_count = 3;
  demo_step(0, KIND_WALK, "", 0x555555, "Walk 2 min", "to Spadina Ave / King St W \xc2\xb7 120 m", 0);
  s_steps[0].end = s_steps[0].epoch + 120;
  demo_step(1, KIND_STREETCAR, "510", 0xFF0000, "510 Spadina to Union Stn", "Board at Spadina Ave / King St W", 5);
  s_steps[1].live = true;
  demo_step(2, KIND_STREETCAR, "510", 0xFF0000, "Get off at Union Stn", "4 stops \xc2\xb7 8 min ride", 11);
  demo_step(3, KIND_SUBWAY, "1", 0xFFCC00, "Line 1 to Finch", "Board at Union", 14);
  s_steps[3].live = true;
  s_steps[3].delay = 2;
  demo_step(4, KIND_SUBWAY, "1", 0xFFCC00, "Get off at King", "1 stop \xc2\xb7 2 min ride", 16);
  demo_step(5, KIND_ARRIVE, "", 0x00AA55, "Arrive", "at 9:24", 20);
  s_step_count = 6;
}

static int s_demo_screen;
static void demo_tap(AccelAxisType axis, int32_t dir) {
  s_demo_screen++;
  s_last_phone = now_s();
  switch (s_demo_screen) {
    case 1: list_open(&s_dep_list); break;
    case 2: s_place_results = false; list_open(&s_place_list); s_place_list.sel = 1; list_dirty(&s_place_list); break;
    case 3: list_open(&s_trip_list); break;
    case 4:
      // Walking to the 510: the countdown to make it, green with time to spare.
      s_step = 0; s_auto_step = 0; s_following = true;
      snprintf(s_gps, sizeof(s_gps), "GPS 12 m");
      show_steps();
      break;
    case 5:
      // Still 200 s of walking left by GPS: tight, so yellow.
      s_walk_left = 200;
      if (s_step_layer) { layer_mark_dirty(s_step_layer); }
      break;
    case 6:
      s_walk_left = -1; s_step = 1; s_auto_step = 1;
      if (s_step_layer) { layer_mark_dirty(s_step_layer); }
      break;
    case 7:
      // On the 510: the live stops-left count.
      s_banner[0] = 0; s_step = 2; s_auto_step = 2; s_stops_left = 3;
      if (s_step_layer) { layer_mark_dirty(s_step_layer); }
      break;
    case 8:
      // Peeking ahead at the next step; it goes back by itself.
      s_step = 3; s_peek_until = now_s() + 24;
      if (s_step_layer) { layer_mark_dirty(s_step_layer); }
      break;
    case 9:
      s_peek_until = 0;
      s_step = 4;
      s_auto_step = 4;
      s_stops_left = 1;
      snprintf(s_banner, sizeof(s_banner), "Get off next: King");
      s_banner_alert = ALERT_GET_OFF_NEXT;
      if (s_step_layer) { layer_mark_dirty(s_step_layer); }
      break;
  }
}
#endif

// ---------------------------------------------------------------- app

static void init(void) {
  theme_load();
  s_big = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_BIG_64));
  s_route28 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_ROUTE_28));
  s_route20 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_ROUTE_20));
  s_g14 = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  s_g14b = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  s_g18 = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  s_g18b = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_g24b = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_g28b = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);

  s_dep_list = (List){ .count = deps_count, .row = deps_row, .head = deps_head, .empty = deps_empty,
                       .footer = s_dep_footer, .select = deps_select };
  s_place_list = (List){ .big = true, .count = places_count, .row = places_row, .head = places_head, .empty = places_empty,
                         .select = places_select };
  s_trip_list = (List){ .count = trips_count, .row = trips_row, .head = trips_head, .empty = trips_empty,
                        .select = trips_select };
  list_init(&s_dep_list);
  list_init(&s_place_list);
  list_init(&s_trip_list);

  s_step_win = window_create();
  window_set_background_color(s_step_win, BG);
  window_set_click_config_provider(s_step_win, step_clicks);
  window_set_window_handlers(s_step_win, (WindowHandlers){ .load = step_load, .unload = step_unload });

  s_stop_win = window_create();
  window_set_background_color(s_stop_win, BG);
  window_set_click_config_provider(s_stop_win, stop_clicks);
  window_set_window_handlers(s_stop_win, (WindowHandlers){ .load = stop_load, .unload = stop_unload });
  window_stack_push(s_stop_win, false);

  if (launch_reason() == APP_LAUNCH_WAKEUP) {
    // A departure reminder: buzz so the wearer heads out.
    static const uint32_t segs[] = { 400, 200, 400, 200, 400 };
    vibes_enqueue_custom_pattern((VibePattern){ .durations = segs, .num_segments = 5 });
  }

  tick_timer_service_subscribe(MINUTE_UNIT, tick);
#ifdef DEMO
  demo_fill();
  accel_tap_service_subscribe(demo_tap);
#else
  app_message_register_inbox_received(inbox);
  app_message_open(512, 256);
  send_cmd(CMD_HELLO, 0);
  s_refresh = app_timer_register(REFRESH_MS, refresh_tick, NULL);
#endif
}

static void deinit(void) {
  if (s_refresh) { app_timer_cancel(s_refresh); }
  if (s_dictation) { dictation_session_destroy(s_dictation); }
  window_destroy(s_stop_win);
  window_destroy(s_step_win);
  window_destroy(s_dep_list.win);
  window_destroy(s_place_list.win);
  window_destroy(s_trip_list.win);
  fonts_unload_custom_font(s_big);
  fonts_unload_custom_font(s_route28);
  fonts_unload_custom_font(s_route20);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
