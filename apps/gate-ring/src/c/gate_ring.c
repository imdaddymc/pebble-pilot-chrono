// Gate Ring: your Toronto Pearson flights on Pebble Round 2.
// The phone reads Pearson's public flight board; the watch draws and takes buttons.
//
// Flight card (opens first): one of your flights with gate, time, security wait or bag carousel,
// and a countdown to boarding (or landing) that also fills the ring round the bezel.
// Up/Down: previous/next flight. Select: menu (departures, arrivals, security lines).
// Hold Select: stop following this flight. Back: exit.

#include <pebble.h>

enum { CMD_HELLO, CMD_BOARD, CMD_FLIGHT, CMD_TRACK, CMD_UNTRACK, CMD_REFRESH, CMD_SECURITY };
enum { TYPE_STATUS = 1, TYPE_MINE, TYPE_BOARD, TYPE_DETAIL, TYPE_ALERT, TYPE_SECURITY };
enum { SCREEN_MINE, SCREEN_BOARD, SCREEN_SECURITY, SCREEN_DETAIL };
enum { ST_UNKNOWN, ST_ONTIME, ST_EARLY, ST_DELAYED, ST_CANCELLED, ST_DEPARTED, ST_ARRIVED, ST_LANDED, ST_DIVERTED };

#define W 260
#define C 130
#define MAX_MINE 8
#define MAX_BOARD 24
#define MAX_SEC 8
#define RING_SPAN 10800       // a full ring is three hours
#define WAKE_BOARD_S (15 * 60)
#define WAKE_LAND_S (20 * 60)
#define PERSIST_WAKE_MSG 1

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

#include "fit.h"

typedef struct {
  char key[24], num[10], city[31], code[5], label[24], term[4], gate[8], extra[28];
  int32_t sched, est, board, closes;
  int8_t kind, status, tracked;
  int16_t wait;
  GColor colour;
} Flight;

typedef struct { char title[24]; char sub[32]; } SecRow;

static Flight s_mine[MAX_MINE];
static int s_mine_count, s_mine_sel;
static bool s_mine_loaded;
static char s_mine_status[64] = "Checking Pearson...";
static Flight s_board[MAX_BOARD];
static int s_board_count, s_board_kind, s_board_term;   // term: 0 all, 1 T1, 2 T3
static char s_board_status[64] = "Loading...";
static Flight s_detail;
static bool s_detail_loaded;
static char s_detail_status[64];
static SecRow s_sec[MAX_SEC];
static int s_sec_count;
static char s_sec_status[64] = "Loading...";
static char s_banner[61];
static AppTimer *s_banner_timer;

static GFont s_big, s_num30, s_num20, s_g14, s_g14b, s_g18, s_g18b, s_g24b;

static void send_cmd(int cmd, int arg, const char *t);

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
  int y = c.r * 3 + c.g * 6 + c.b * 1;
  return y >= 15;
}

static int32_t now_s(void) { return (int32_t)time(NULL); }

static void fmt_clock(char *buf, size_t n, int32_t epoch) {
  if (!epoch) { snprintf(buf, n, "--"); return; }
  time_t t = epoch;
  strftime(buf, n, clock_is_24h_style() ? "%H:%M" : "%l:%M", localtime(&t));
  if (buf[0] == ' ') { memmove(buf, buf + 1, strlen(buf)); }
}

// "1:24" for an hour or more, "42" (minutes) under an hour, "14h" past ten hours.
static void fmt_left(char *buf, size_t n, int secs, bool *is_min) {
  int m = secs <= 0 ? 0 : (secs + 59) / 60;
  *is_min = m < 60;
  if (m < 60) { snprintf(buf, n, "%d", m); }
  else if (m < 600) { snprintf(buf, n, "%d:%02d", m / 60, m % 60); }
  else { snprintf(buf, n, "%dh", m / 60); }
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

static void bezel(GContext *ctx, GRect b, GColor c, int width) {
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_radial(ctx, b, GOvalScaleModeFitCircle, width, 0, TRIG_MAX_ANGLE);
}

static void pill(GContext *ctx, const char *t, GColor c, int cy) {
  int w = text_width(t, s_g18b) + 20;
  if (w > 200) { w = 200; }
  GRect r = GRect(C - w / 2, cy - 11, w, 22);
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_rect(ctx, r, 11, GCornersAll);
  text(ctx, t, s_g18b, GRect(r.origin.x + 4, cy - 13, w - 8, 22), GTextAlignmentCenter,
       is_light(c) ? GColorBlack : GColorWhite);
}

// ---------------------------------------------------------------- what a flight is doing now

typedef struct { int32_t target; const char *label; bool countdown; const char *big; } Phase;

static Phase phase_of(const Flight *f) {
  int32_t t = now_s();
  Phase p = { 0, "", false, NULL };
  if (f->status == ST_CANCELLED) { p.big = "Cancelled"; p.label = "Check with your airline"; return p; }
  if (f->status == ST_DIVERTED) { p.big = "Diverted"; p.label = "Check with your airline"; return p; }
  if (f->kind == 0) {
    if (f->status == ST_DEPARTED) { p.big = "Departed"; return p; }
    if (f->board && t < f->board) { p.target = f->board; p.label = "to boarding (est.)"; p.countdown = true; }
    else if (f->closes && t < f->closes) { p.target = f->closes; p.label = "boarding \xc2\xb7 gate closes"; p.countdown = true; }
    else if (t < f->est) { p.target = f->est; p.label = "to departure"; p.countdown = true; }
    else { p.big = "Departing"; }
  } else {
    if (f->status == ST_LANDED || f->status == ST_ARRIVED) { p.big = "Landed"; return p; }
    if (t < f->est) { p.target = f->est; p.label = "to landing"; p.countdown = true; }
    else { p.big = "Landing"; }
  }
  return p;
}

static void draw_ring(GContext *ctx, GRect b, const Flight *f) {
  bezel(ctx, b, FAINT, 10);
  GRect mid = grect_inset(b, GEdgeInsets(5));
  graphics_context_set_fill_color(ctx, BG);
  for (int m = 30; m < 180; m += 30) {   // half-hour ticks on a three-hour ring
    GPoint p = gpoint_from_polar(mid, GOvalScaleModeFitCircle, TRIG_MAX_ANGLE * m / 180);
    graphics_fill_circle(ctx, p, m % 60 == 0 ? 2 : 1);
  }
  if (!f) { return; }
  Phase p = phase_of(f);
  if (!p.countdown) { return; }
  int secs = p.target - now_s();
  if (secs <= 0) { return; }
  if (secs > RING_SPAN) { secs = RING_SPAN; }
  graphics_context_set_fill_color(ctx, f->colour);
  graphics_fill_radial(ctx, grect_inset(b, GEdgeInsets(2)), GOvalScaleModeFitCircle, 6, 0,
                       (int32_t)TRIG_MAX_ANGLE * secs / RING_SPAN);
}

// The middle column (a time) gets 72 px, the side ones 56, so neighbours never touch.
static void column(GContext *ctx, int cx, int w, const char *label, const char *value) {
  text(ctx, label, s_g14, GRect(cx - w / 2, 114, w, 18), GTextAlignmentCenter, MUTED);
  text(ctx, value, fit_width(value, s_num30) <= w ? s_num30 : s_num20, GRect(cx - w / 2, 126, w, 36),
       GTextAlignmentCenter, INK);
}

static void draw_flight(GContext *ctx, const Flight *f, const char *eyebrow) {
  char buf[48];
  fit_center(ctx, eyebrow, s_g14b, NULL, NULL, 18, 18, 0, 118, HINTS_NONE, ACCENT);
  text(ctx, f->num, s_num30, GRect(40, 30, W - 80, 36), GTextAlignmentCenter, INK);
  char alt[16] = "";
  if (f->code[0]) {
    snprintf(buf, sizeof(buf), "%s %s %s", f->kind == 0 ? "to" : "from", f->city, f->code);
    snprintf(alt, sizeof(alt), "%s %s", f->kind == 0 ? "to" : "from", f->code);   // long city: the airport code
  } else { snprintf(buf, sizeof(buf), "%s %s", f->kind == 0 ? "to" : "from", f->city); }
  fit_center(ctx, buf, s_g18, NULL, alt, 64, 22, 0, 116, HINTS_ALL, MUTED);
  if (f->label[0]) { pill(ctx, f->label, f->colour, 98); }

  char gate[8], when[8], third[8];
  snprintf(gate, sizeof(gate), "%s", f->gate[0] ? f->gate : "--");
  fmt_clock(when, sizeof(when), f->est);
  if (f->kind == 0) {
    if (f->wait >= 5) { snprintf(third, sizeof(third), "%dm", f->wait); }
    else if (f->wait >= 0) { snprintf(third, sizeof(third), "<5m"); } else { snprintf(third, sizeof(third), "--"); }
    column(ctx, 60, 56, "GATE", gate);
    column(ctx, C, 72, "DEP", when);
    column(ctx, 200, 56, "SEC", third);
  } else {
    snprintf(third, sizeof(third), "%s", f->extra[0] ? f->extra : "--");
    column(ctx, 60, 56, "GATE", gate);
    column(ctx, C, 72, "ARR", when);
    column(ctx, 200, 56, "BAGS", third);
  }

  if (s_banner[0]) {
    // The alert takes the countdown's place, in a box left of the down arrow.
    const char *msg = s_banner;
    size_t nl = strlen(f->num);
    if (nl && strncmp(msg, f->num, nl) == 0 && msg[nl] == ':') { msg += nl + 1; while (*msg == ' ') { msg++; } }
    graphics_context_set_fill_color(ctx, BAND);
    graphics_fill_rect(ctx, GRect(44, 166, 164, 48), 8, GCornersAll);
    fit_two(ctx, msg, s_g18b, s_g14b, GRect(44, 166, 164, 48), GColorWhite);
  } else {
    Phase p = phase_of(f);
    if (p.countdown) {
      bool is_min;
      fmt_left(buf, sizeof(buf), p.target - now_s(), &is_min);
      int w = text_width(buf, s_big);
      text(ctx, buf, s_big, GRect(C - w / 2 - 2, 158, w + 4, 50), GTextAlignmentCenter, INK);
      if (is_min) { text(ctx, "min", s_g18b, GRect(C + w / 2 + 4, 182, 40, 22), GTextAlignmentLeft, MUTED); }
      centered(ctx, p.label, s_g18, 201, 22, INK);
    } else if (p.big) {
      // The pill already says "Landed" or "Departed", so say when instead of repeating it.
      const char *big = p.big;
      char ago[32];
      bool done = f->status == ST_LANDED || f->status == ST_ARRIVED || f->status == ST_DEPARTED;
      int secs = now_s() - f->est;
      if (done && f->est && secs >= 0) {
        if (secs < 3600) { snprintf(ago, sizeof(ago), "%s %d min ago", p.big, (secs + 30) / 60); }
        else { char clk[8]; fmt_clock(clk, sizeof(clk), f->est); snprintf(ago, sizeof(ago), "%s at %s", p.big, clk); }
        big = ago;
      }
      fit_center(ctx, big, s_g24b, s_g18b, NULL, 170, 30, 0, 116, HINTS_ARROWS,
                 f->status == ST_CANCELLED || f->status == ST_DIVERTED ? f->colour : INK);
      if (p.label[0]) { fit_center(ctx, p.label, s_g18, s_g14, NULL, 200, 22, 0, 116, HINTS_ARROWS, MUTED); }
    }
  }
  if (f->kind == 0 && f->extra[0]) {
    fit_center(ctx, f->extra, s_g14, NULL, NULL, 224, 18, 0, 122, HINTS_NONE, MUTED);
  } else if (f->kind == 1 && f->extra[0] && (f->status == ST_LANDED || f->status == ST_ARRIVED)) {
    snprintf(buf, sizeof(buf), "Bags at carousel %s", f->extra);
    fit_center(ctx, buf, s_g14, NULL, NULL, 224, 18, 0, 122, HINTS_NONE, MUTED);
  }
}

static void eyebrow_of(const Flight *f, char *buf, size_t n, int i, int count) {
  const char *k = f->kind == 0 ? "DEP" : "ARR";
  if (count > 1) { snprintf(buf, n, "%s \xc2\xb7 %s \xc2\xb7 %d/%d", k, f->term, i + 1, count); }
  else { snprintf(buf, n, "%s \xc2\xb7 %s", k, f->term); }
}

// ---------------------------------------------------------------- banner (alerts)

static Layer *s_card_layer, *s_detail_layer;

static void banner_clear(void *data) {
  s_banner_timer = NULL;
  s_banner[0] = 0;
  if (s_card_layer) { layer_mark_dirty(s_card_layer); }
  if (s_detail_layer) { layer_mark_dirty(s_detail_layer); }
}

static void banner(const char *msg, int secs) {
  snprintf(s_banner, sizeof(s_banner), "%s", msg);
  if (s_banner_timer) { app_timer_cancel(s_banner_timer); }
  s_banner_timer = app_timer_register(secs * 1000, banner_clear, NULL);
  if (s_card_layer) { layer_mark_dirty(s_card_layer); }
  if (s_detail_layer) { layer_mark_dirty(s_detail_layer); }
}

// ---------------------------------------------------------------- my flights (home card)

static Window *s_card_win;

static void card_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, BG);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  Flight *f = s_mine_count ? &s_mine[s_mine_sel] : NULL;
  draw_ring(ctx, b, f);
  if (!f) {
    centered(ctx, "GATE RING \xc2\xb7 PEARSON", s_g14b, 40, 18, ACCENT);
    centered(ctx, s_mine_loaded ? "No flights yet" : "Your flights", s_g24b, 74, 30, INK);
    text(ctx, s_mine_loaded ? s_mine_status : "Checking Pearson...", s_g18, GRect(44, 108, W - 88, 70), GTextAlignmentCenter, MUTED);
    text(ctx, "Select: departures, arrivals and security lines", s_g14, GRect(56, 184, W - 112, 40), GTextAlignmentCenter, MUTED);
    if (s_banner[0]) { fit_center(ctx, s_banner, s_g18b, s_g14b, NULL, 150, 30, 0, 116, HINTS_ALL, ACCENT); }
    graphics_context_set_fill_color(ctx, INK);
    graphics_fill_circle(ctx, HINT_SEL, 4);
    return;
  }
  char eb[48];
  eyebrow_of(f, eb, sizeof(eb), s_mine_sel, s_mine_count);
  draw_flight(ctx, f, eb);
  if (s_mine_count > 1) {
    triangle(ctx, HINT_UP, true, s_mine_sel > 0 ? INK : FAINT);
    triangle(ctx, HINT_DOWN, false, s_mine_sel + 1 < s_mine_count ? INK : FAINT);
  }
  graphics_context_set_fill_color(ctx, INK);
  graphics_fill_circle(ctx, HINT_SEL, 4);
}

static void card_move(int d) {
  if (s_mine_sel + d < 0 || s_mine_sel + d >= s_mine_count) { return; }
  s_mine_sel += d;
  layer_mark_dirty(s_card_layer);
}

static void show_menu(void);
static void card_up(ClickRecognizerRef r, void *c) { card_move(-1); }
static void card_down(ClickRecognizerRef r, void *c) { card_move(1); }
static void card_select(ClickRecognizerRef r, void *c) { show_menu(); }
static void card_long(ClickRecognizerRef r, void *c) {
  if (!s_mine_count) { send_cmd(CMD_REFRESH, 0, NULL); banner("Checking Pearson...", 4); return; }
  Flight *f = &s_mine[s_mine_sel];
  if (f->tracked == 2) { banner("This one is in your phone settings", 5); return; }
  send_cmd(CMD_UNTRACK, 0, f->key);
  vibes_short_pulse();
  char msg[48];
  snprintf(msg, sizeof(msg), "Stopped following %s", f->num);
  banner(msg, 4);
}

static void card_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, card_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, card_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, card_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 700, card_long, NULL);
}

static void card_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_card_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_card_layer, card_update);
  layer_add_child(root, s_card_layer);
}

static void card_unload(Window *w) {
  layer_destroy(s_card_layer);
  s_card_layer = NULL;
}

// ---------------------------------------------------------------- one flight from a board

static Window *s_detail_win;

static void detail_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, BG);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  if (!s_detail.key[0]) {
    draw_ring(ctx, b, NULL);
    text(ctx, s_detail_status, s_g18, GRect(44, 100, W - 88, 60), GTextAlignmentCenter, MUTED);
    return;
  }
  draw_ring(ctx, b, &s_detail);
  char eb[48];
  eyebrow_of(&s_detail, eb, sizeof(eb), 0, 1);
  draw_flight(ctx, &s_detail, eb);
  if (!s_banner[0] && s_detail_status[0] && !s_detail_loaded) {
    fit_center(ctx, s_detail_status, s_g14, NULL, NULL, 224, 18, 0, 122, HINTS_NONE, MUTED);
  }
  graphics_context_set_fill_color(ctx, s_detail.tracked ? FAINT : INK);
  graphics_fill_circle(ctx, HINT_SEL, 4);
}

static void detail_select(ClickRecognizerRef r, void *c) {
  if (!s_detail.key[0]) { return; }
  char msg[48];
  if (s_detail.tracked) {
    snprintf(msg, sizeof(msg), "Already following %s", s_detail.num);
    banner(msg, 4);
    return;
  }
  send_cmd(CMD_TRACK, 0, s_detail.key);
  s_detail.tracked = 1;
  vibes_short_pulse();
  snprintf(msg, sizeof(msg), "Following %s. It's on your home screen.", s_detail.num);
  banner(msg, 5);
}

static void detail_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_SELECT, detail_select);
}

static void detail_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_detail_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_detail_layer, detail_update);
  layer_add_child(root, s_detail_layer);
}

static void detail_unload(Window *w) {
  layer_destroy(s_detail_layer);
  s_detail_layer = NULL;
}

static void show_detail(const Flight *from_board) {
  s_detail = *from_board;      // show the board's copy at once; the phone sends a fresh one
  s_detail_loaded = false;
  snprintf(s_detail_status, sizeof(s_detail_status), "Select: follow this flight");
  if (!window_stack_contains_window(s_detail_win)) { window_stack_push(s_detail_win, true); }
  else if (s_detail_layer) { layer_mark_dirty(s_detail_layer); }
  send_cmd(CMD_FLIGHT, 0, s_detail.key);
}

// ---------------------------------------------------------------- round list (menu, boards, security)

#define ROW_PITCH 46
#define BAND_Y 100
#define BAND_H 60
#define ROWS_Y 62
#define ROWS_H 136

typedef struct { char title[49]; char sub[49]; char chip[10]; char alt[24]; GColor colour; } Row;   // alt: title if too long

typedef struct {
  Window *win;
  Layer *base, *rows, *band, *top;
  int sel;
  int (*count)(void);
  void (*row)(int i, Row *r);
  void (*head)(char *eyebrow, size_t en, char *title, size_t tn);
  const char *(*empty)(void);
  const char *footer;
  void (*select)(int i);
  void (*long_select)(int i);
} List;

static List s_menu, s_board_list, s_sec_list;

static List *list_of(Layer *layer) { return *(List **)layer_get_data(layer); }

static void list_base_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, BG);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  char eyebrow[48], title[48];
  l->head(eyebrow, sizeof(eyebrow), title, sizeof(title));
  fit_center(ctx, eyebrow, s_g14b, NULL, NULL, 20, 18, 0, 122, HINTS_NONE, ACCENT);
  fit_center(ctx, title, s_g18b, NULL, NULL, 35, 24, 0, 122, HINTS_NONE, INK);
  if (l->count() == 0) {
    // Short news in big type; a longer reason (what went wrong and what to do) in smaller type.
    const char *e = l->empty();
    int h = graphics_text_layout_get_content_size(e, s_g24b, GRect(0, 0, W - 80, 200), GTextOverflowModeWordWrap,
                                                  GTextAlignmentCenter).h;
    if (h <= 60) { text(ctx, e, s_g24b, GRect(40, 96, W - 80, 80), GTextAlignmentCenter, MUTED); }
    else { text(ctx, e, s_g18b, GRect(40, 96, W - 80, 90), GTextAlignmentCenter, MUTED); }
    return;
  }
  if (l->footer) { fit_center(ctx, l->footer, s_g14, NULL, NULL, 206, 18, 0, 116, HINTS_ARROWS, MUTED); }
}

static int row_center(List *l, int i) { return BAND_Y + BAND_H / 2 + (i - l->sel) * ROW_PITCH; }

static void row_line(Row *r, char *buf, size_t n, char *alt, size_t an) {
  if (r->chip[0]) {
    snprintf(buf, n, "%s  %s", r->chip, r->title);
    if (r->alt[0]) { snprintf(alt, an, "%s  %s", r->chip, r->alt); } else { alt[0] = 0; }
  } else {
    snprintf(buf, n, "%s", r->title);
    snprintf(alt, an, "%s", r->alt);
  }
}

static void list_rows_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  int n = l->count();
  Row r;
  char line[64], alt[40];
  for (int i = l->sel - 2; i <= l->sel + 2; i++) {
    if (i < 0 || i >= n || i == l->sel) { continue; }
    memset(&r, 0, sizeof(r));
    l->row(i, &r);
    row_line(&r, line, sizeof(line), alt, sizeof(alt));
    fit_center(ctx, line, s_g18b, NULL, alt, row_center(l, i) - ROWS_Y - 13, 24, ROWS_Y, 118, HINTS_ARROWS, MUTED);
  }
}

static void list_band_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  if (l->count() == 0) { return; }
  graphics_context_set_fill_color(ctx, BAND);
  graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);
  Row r;
  memset(&r, 0, sizeof(r));
  l->row(l->sel, &r);
  int cy = BAND_H / 2, x = 30, w = W - 60;
  if (r.chip[0]) {
    int cw = text_width(r.chip, s_num20) + 14;
    GRect c = GRect(30, cy - 13, cw, 26);
    graphics_context_set_fill_color(ctx, r.colour);
    graphics_fill_rect(ctx, c, 5, GCornersAll);
    text(ctx, r.chip, s_num20, GRect(30, cy - 14, cw, 26), GTextAlignmentCenter, is_light(r.colour) ? GColorBlack : GColorWhite);
    x = 30 + cw + 8;
    w = W - 26 - x;
  }
  int hints = l->select ? HINTS_ALL : HINTS_ARROWS;
  if (x > 30) {
    if (r.sub[0]) {
      fit_left(ctx, r.title, s_g18b, NULL, r.alt, x, cy - 26, w, 24, BAND_Y, 118, hints, GColorWhite);
      fit_left(ctx, r.sub, s_g18, s_g14, NULL, x, cy - 4, w, 24, BAND_Y, 118, hints, GColorWhite);
    } else {
      fit_left(ctx, r.title, s_g24b, s_g18b, r.alt, x, cy - 17, w, 30, BAND_Y, 118, hints, GColorWhite);
    }
  } else if (r.sub[0]) {
    fit_center(ctx, r.title, s_g18b, NULL, r.alt, cy - 26, 24, BAND_Y, 118, hints, GColorWhite);
    fit_center(ctx, r.sub, s_g18, s_g14, NULL, cy - 4, 24, BAND_Y, 118, hints, GColorWhite);
  } else {
    fit_center(ctx, r.title, s_g24b, s_g18b, r.alt, cy - 17, 30, BAND_Y, 118, hints, GColorWhite);
  }
}

static void list_top_draw(Layer *layer, GContext *ctx) {
  List *l = list_of(layer);
  int n = l->count();
  bezel(ctx, layer_get_bounds(layer), FAINT, 6);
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
  layer_mark_dirty(l->base);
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

static void list_open(List *l) {
  l->sel = 0;
  if (!window_stack_contains_window(l->win)) { window_stack_push(l->win, true); }
  else { list_dirty(l); }
}

// ---------------------------------------------------------------- menu

static const char *MENU_TITLES[] = { "Departures", "Arrivals", "Security lines", "Refresh my flights" };
static const char *MENU_SUBS[] = { "Next flights leaving YYZ", "Next flights landing", "Live wait at each checkpoint", "" };

static int menu_count(void) { return 4; }
static void menu_row(int i, Row *r) {
  snprintf(r->title, sizeof(r->title), "%s", MENU_TITLES[i]);
  snprintf(r->sub, sizeof(r->sub), "%s", MENU_SUBS[i]);
}
static void menu_head(char *e, size_t en, char *t, size_t tn) {
  snprintf(e, en, "TORONTO PEARSON");
  snprintf(t, tn, "Gate Ring");
}
static const char *menu_empty(void) { return ""; }

static void open_board(int kind) {
  s_board_kind = kind;
  s_board_count = 0;
  snprintf(s_board_status, sizeof(s_board_status), "Loading...");
  list_open(&s_board_list);
  static const char *TERMS[] = { "", "T1", "T3" };
  send_cmd(CMD_BOARD, kind, TERMS[s_board_term]);
}

static void menu_select(int i) {
  switch (i) {
    case 0: open_board(0); break;
    case 1: open_board(1); break;
    case 2:
      s_sec_count = 0;
      snprintf(s_sec_status, sizeof(s_sec_status), "Loading...");
      list_open(&s_sec_list);
      send_cmd(CMD_SECURITY, 0, NULL);
      break;
    case 3:
      send_cmd(CMD_REFRESH, 0, NULL);
      window_stack_remove(s_menu.win, true);
      banner("Checking Pearson...", 4);
      break;
  }
}

static void show_menu(void) { list_open(&s_menu); }

// ---------------------------------------------------------------- boards

static int board_count(void) { return s_board_count; }
static void board_row(int i, Row *r) {
  Flight *f = &s_board[i];
  char when[8];
  fmt_clock(when, sizeof(when), f->est);
  snprintf(r->chip, sizeof(r->chip), "%s", f->num);
  r->colour = f->colour;
  snprintf(r->title, sizeof(r->title), "%s %s", when, f->city);
  if (f->code[0]) { snprintf(r->alt, sizeof(r->alt), "%s %s", when, f->code); }
  if (f->gate[0]) { snprintf(r->sub, sizeof(r->sub), "%s %s \xc2\xb7 %s", f->term, f->gate, f->label); }
  else { snprintf(r->sub, sizeof(r->sub), "%s \xc2\xb7 %s", f->term, f->label); }
}
static void board_head(char *e, size_t en, char *t, size_t tn) {
  static const char *TERMS[] = { "ALL TERMINALS", "TERMINAL 1", "TERMINAL 3" };
  snprintf(e, en, "%s", TERMS[s_board_term]);
  snprintf(t, tn, "%s", s_board_kind == 0 ? "Departures" : "Arrivals");
}
static const char *board_empty(void) { return s_board_status; }
static void board_select(int i) { show_detail(&s_board[i]); }
static void board_long(int i) {
  s_board_term = (s_board_term + 1) % 3;
  open_board(s_board_kind);
}

// ---------------------------------------------------------------- security lines

static int sec_count(void) { return s_sec_count; }
static void sec_row(int i, Row *r) {
  snprintf(r->title, sizeof(r->title), "%s", s_sec[i].title);
  snprintf(r->sub, sizeof(r->sub), "%s", s_sec[i].sub);
}
static void sec_head(char *e, size_t en, char *t, size_t tn) {
  snprintf(e, en, "LIVE WAIT");
  snprintf(t, tn, "Security lines");
}
static const char *sec_empty(void) { return s_sec_status; }

// ---------------------------------------------------------------- phone messages

static void send_cmd(int cmd, int arg, const char *t) {
#ifndef DEMO
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) { return; }
  dict_write_int32(it, MESSAGE_KEY_Cmd, cmd);
  dict_write_int32(it, MESSAGE_KEY_Arg, arg);
  if (t) { dict_write_cstring(it, MESSAGE_KEY_Text, t); }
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

static void read_flight(DictionaryIterator *it, Flight *f) {
  get_str(it, MESSAGE_KEY_Key, f->key, sizeof(f->key));
  get_str(it, MESSAGE_KEY_Num, f->num, sizeof(f->num));
  get_str(it, MESSAGE_KEY_Text, f->city, sizeof(f->city));
  get_str(it, MESSAGE_KEY_Sub, f->code, sizeof(f->code));
  get_str(it, MESSAGE_KEY_Label, f->label, sizeof(f->label));
  get_str(it, MESSAGE_KEY_Term, f->term, sizeof(f->term));
  get_str(it, MESSAGE_KEY_Gate, f->gate, sizeof(f->gate));
  get_str(it, MESSAGE_KEY_Extra, f->extra, sizeof(f->extra));
  f->sched = geti(it, MESSAGE_KEY_Sched, 0);
  f->est = geti(it, MESSAGE_KEY_Est, 0);
  f->board = geti(it, MESSAGE_KEY_Board, 0);
  f->closes = geti(it, MESSAGE_KEY_Closes, 0);
  f->kind = geti(it, MESSAGE_KEY_Kind, 0);
  f->status = geti(it, MESSAGE_KEY_Status, 0);
  f->tracked = geti(it, MESSAGE_KEY_Tracked, 0);
  f->wait = geti(it, MESSAGE_KEY_Wait, -1);
  f->colour = GColorFromHEX(geti(it, MESSAGE_KEY_Color, 0xAAAAAA));
}

static void dirty_all(void) {
  if (s_card_layer) { layer_mark_dirty(s_card_layer); }
  if (s_detail_layer) { layer_mark_dirty(s_detail_layer); }
  list_dirty(&s_board_list);
  list_dirty(&s_sec_list);
}

static void inbox(DictionaryIterator *it, void *ctx) {
  theme_received(it);
  int type = geti(it, MESSAGE_KEY_Type, 0);
  int i = geti(it, MESSAGE_KEY_Index, 0), n = geti(it, MESSAGE_KEY_Count, 0);
  switch (type) {
    case TYPE_STATUS: {
      int screen = geti(it, MESSAGE_KEY_Arg, 0);
      if (screen == SCREEN_BOARD) { get_str(it, MESSAGE_KEY_Text, s_board_status, sizeof(s_board_status)); s_board_count = 0; }
      else if (screen == SCREEN_SECURITY) { get_str(it, MESSAGE_KEY_Text, s_sec_status, sizeof(s_sec_status)); s_sec_count = 0; }
      else if (screen == SCREEN_DETAIL) { get_str(it, MESSAGE_KEY_Text, s_detail_status, sizeof(s_detail_status)); }
      else { get_str(it, MESSAGE_KEY_Text, s_mine_status, sizeof(s_mine_status)); }
      break;
    }
    case TYPE_MINE: {
      s_mine_loaded = true;
      if (n == 0) { s_mine_count = 0; s_mine_sel = 0; get_str(it, MESSAGE_KEY_Text, s_mine_status, sizeof(s_mine_status)); break; }
      if (i >= MAX_MINE) { break; }
      // Keep the same flight on screen when the list is refreshed.
      char key[24];
      get_str(it, MESSAGE_KEY_Key, key, sizeof(key));
      bool was_selected = s_mine_sel < s_mine_count && strcmp(s_mine[s_mine_sel].key, key) == 0;
      read_flight(it, &s_mine[i]);
      s_mine_count = n < MAX_MINE ? n : MAX_MINE;
      if (was_selected) { s_mine_sel = i; }
      if (s_mine_sel >= s_mine_count) { s_mine_sel = 0; }
      break;
    }
    case TYPE_BOARD: {
      if (geti(it, MESSAGE_KEY_Arg, 0) != s_board_kind || i >= MAX_BOARD) { break; }
      read_flight(it, &s_board[i]);
      s_board_count = i == 0 ? 1 : (i + 1 > s_board_count ? i + 1 : s_board_count);
      break;
    }
    case TYPE_DETAIL: {
      char key[24];
      get_str(it, MESSAGE_KEY_Key, key, sizeof(key));
      if (strcmp(key, s_detail.key) != 0) { break; }
      read_flight(it, &s_detail);
      s_detail_loaded = true;
      break;
    }
    case TYPE_SECURITY:
      if (i >= MAX_SEC) { break; }
      get_str(it, MESSAGE_KEY_Text, s_sec[i].title, sizeof(s_sec[i].title));
      get_str(it, MESSAGE_KEY_Sub, s_sec[i].sub, sizeof(s_sec[i].sub));
      s_sec_count = i + 1;
      break;
    case TYPE_ALERT: {
      char msg[61], key[24];
      get_str(it, MESSAGE_KEY_Text, msg, sizeof(msg));
      get_str(it, MESSAGE_KEY_Key, key, sizeof(key));
      for (int k = 0; k < s_mine_count; k++) {
        if (strcmp(s_mine[k].key, key) == 0) { s_mine_sel = k; }
      }
      light_enable_interaction();
      vibes_double_pulse();
      // Show it on the home card, on top of whatever was open.
      while (window_stack_get_top_window() != s_card_win && window_stack_contains_window(s_card_win)) { window_stack_pop(false); }
      banner(msg, 30);
      break;
    }
  }
  dirty_all();
}

// ---------------------------------------------------------------- reminders when the app is closed

// Schedules the watch to open Gate Ring before boarding (or before landing, for pick-ups).
static void schedule_wakeup(void) {
  wakeup_cancel_all();
  int32_t t = now_s(), best = 0;
  int best_i = -1;
  for (int i = 0; i < s_mine_count; i++) {
    Flight *f = &s_mine[i];
    if (f->status == ST_CANCELLED || f->status == ST_DEPARTED || f->status == ST_LANDED || f->status == ST_ARRIVED) { continue; }
    int32_t at = f->kind == 0 ? (f->board ? f->board - WAKE_BOARD_S : 0) : f->est - WAKE_LAND_S;
    if (at < t + 120) { continue; }
    if (!best || at < best) { best = at; best_i = i; }
  }
  if (best_i < 0) { return; }
  Flight *f = &s_mine[best_i];
  char msg[61];
  if (f->kind == 0) {
    if (f->gate[0]) { snprintf(msg, sizeof(msg), "%s boards in about 15 min at gate %s", f->num, f->gate); }
    else { snprintf(msg, sizeof(msg), "%s boards in about 15 min", f->num); }
  } else {
    snprintf(msg, sizeof(msg), "%s lands in about 20 min", f->num);
  }
  persist_write_string(PERSIST_WAKE_MSG, msg);
  wakeup_schedule(best, 0, true);
}

static void tick(struct tm *t, TimeUnits u) { theme_tick(); dirty_all(); }

// ---------------------------------------------------------------- demo data (screenshots)

#ifdef DEMO
static void demo_flight(Flight *f, const char *num, const char *city, const char *code, int kind, int status,
                        const char *label, int colour, const char *term, const char *gate, int est_min, int lead,
                        const char *extra, int wait) {
  memset(f, 0, sizeof(*f));
  snprintf(f->key, sizeof(f->key), "DEMO%s", num);
  snprintf(f->num, sizeof(f->num), "%s", num);
  snprintf(f->city, sizeof(f->city), "%s", city);
  snprintf(f->code, sizeof(f->code), "%s", code);
  snprintf(f->label, sizeof(f->label), "%s", label);
  snprintf(f->term, sizeof(f->term), "%s", term);
  snprintf(f->gate, sizeof(f->gate), "%s", gate);
  snprintf(f->extra, sizeof(f->extra), "%s", extra);
  f->kind = kind;
  f->status = status;
  f->colour = GColorFromHEX(colour);
  f->est = now_s() + est_min * 60 + 20;
  f->sched = f->est;
  f->board = kind == 0 ? f->est - lead * 60 : 0;
  f->closes = kind == 0 ? f->est - 15 * 60 : 0;
  f->wait = wait;
  f->tracked = 1;
}

static void demo_fill(void) {
  demo_flight(&s_mine[0], "AC 856", "London", "LHR", 0, ST_ONTIME, "On time", 0x00AA55, "T1", "E73", 129, 45,
              "Check-in aisle 3", 5);
  demo_flight(&s_mine[1], "WS 1234", "Calgary", "YYC", 0, ST_DELAYED, "Delayed 35 min", 0xFFAA00, "T3", "B20", 52, 30,
              "Check-in 205-225", 12);
  demo_flight(&s_mine[2], "PD 318", "Vancouver", "YVR", 1, ST_LANDED, "Landed", 0x55AAFF, "T3", "B19", -6, 0, "2", -1);
  s_mine_count = 3;
  s_mine_loaded = true;
  const char *nums[] = { "AC 472", "PD 225", "WS 627", "AA 2589", "AC 8448", "UA 1062" };
  const char *cities[] = { "Ottawa", "Thunder Bay", "Fort Lauderdale", "Miami", "Ottawa", "Houston" };
  const char *codes[] = { "YOW", "YQT", "FLL", "MIA", "YOW", "IAH" };
  const char *labels[] = { "Delayed 30 min", "On time", "On time", "Cancelled", "Delayed 25 min", "On time" };
  const int cols[] = { 0xFFAA00, 0x00AA55, 0x00AA55, 0xFF0055, 0xFFAA00, 0x00AA55 };
  const int sts[] = { ST_DELAYED, ST_ONTIME, ST_ONTIME, ST_CANCELLED, ST_DELAYED, ST_ONTIME };
  const char *terms[] = { "T1", "T3", "T3", "T3", "T1", "T1" };
  const char *gates[] = { "D51", "C41", "B20", "A11", "D7", "F98" };
  for (int i = 0; i < 6; i++) {
    demo_flight(&s_board[i], nums[i], cities[i], codes[i], 0, sts[i], labels[i], cols[i], terms[i], gates[i], 20 + i * 9, 30, "", 4);
  }
  s_board_count = 6;
  const char *st[] = { "T1 Canada", "T1 USA", "T1 International", "T3 Canada", "T3 USA", "T3 International" };
  const char *ss[] = { "Under 5 min", "12 min incl. US customs", "8 min", "Under 5 min", "6 min incl. US customs", "10 min" };
  for (int i = 0; i < 6; i++) {
    snprintf(s_sec[i].title, sizeof(s_sec[i].title), "%s", st[i]);
    snprintf(s_sec[i].sub, sizeof(s_sec[i].sub), "%s", ss[i]);
  }
  s_sec_count = 6;
}

static int s_demo_screen;
static void demo_tap(AccelAxisType axis, int32_t dir) {
  s_demo_screen++;
  switch (s_demo_screen) {
    case 1: s_mine_sel = 1; layer_mark_dirty(s_card_layer); break;
    case 2: s_mine_sel = 0; banner("AC 856: Gate now E75 (was E73)", 60); break;
    case 3: banner_clear(NULL); s_mine_sel = 2; layer_mark_dirty(s_card_layer); break;
    case 4: show_menu(); break;
    case 5: s_board_kind = 0; list_open(&s_board_list); s_board_list.sel = 1; list_dirty(&s_board_list); break;
    case 6: list_open(&s_sec_list); break;
    case 7:
      window_stack_remove(s_sec_list.win, false);
      s_board_kind = 1;
      s_board_count = 0;
      snprintf(s_board_status, sizeof(s_board_status), "Allow Gate Ring to use the internet in the Pebble app");
      list_dirty(&s_board_list);
      break;
  }
}
#endif

// ---------------------------------------------------------------- app

static void init(void) {
  theme_load();
  s_big = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_BIG_44));
  s_num30 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_NUM_30));
  s_num20 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_NUM_20));
  s_g14 = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  s_g14b = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  s_g18 = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  s_g18b = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_g24b = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);

  s_menu = (List){ .count = menu_count, .row = menu_row, .head = menu_head, .empty = menu_empty, .select = menu_select };
  s_board_list = (List){ .count = board_count, .row = board_row, .head = board_head, .empty = board_empty,
                         .footer = "Hold Select for terminal", .select = board_select, .long_select = board_long };
  s_sec_list = (List){ .count = sec_count, .row = sec_row, .head = sec_head, .empty = sec_empty };
  list_init(&s_menu);
  list_init(&s_board_list);
  list_init(&s_sec_list);

  s_detail_win = window_create();
  window_set_background_color(s_detail_win, BG);
  window_set_click_config_provider(s_detail_win, detail_clicks);
  window_set_window_handlers(s_detail_win, (WindowHandlers){ .load = detail_load, .unload = detail_unload });

  s_card_win = window_create();
  window_set_background_color(s_card_win, BG);
  window_set_click_config_provider(s_card_win, card_clicks);
  window_set_window_handlers(s_card_win, (WindowHandlers){ .load = card_load, .unload = card_unload });
  window_stack_push(s_card_win, false);

  if (launch_reason() == APP_LAUNCH_WAKEUP) {
    static const uint32_t segs[] = { 400, 200, 400, 200, 400 };
    vibes_enqueue_custom_pattern((VibePattern){ .durations = segs, .num_segments = 5 });
    char msg[61] = "";
    if (persist_exists(PERSIST_WAKE_MSG)) { persist_read_string(PERSIST_WAKE_MSG, msg, sizeof(msg)); }
    if (msg[0]) { banner(msg, 60); }
  }

  tick_timer_service_subscribe(MINUTE_UNIT, tick);
#ifdef DEMO
  demo_fill();
  accel_tap_service_subscribe(demo_tap);
#else
  app_message_register_inbox_received(inbox);
  app_message_open(512, 128);
  send_cmd(CMD_HELLO, 0, NULL);
#endif
}

static void deinit(void) {
#ifndef DEMO
  schedule_wakeup();
#endif
  window_destroy(s_card_win);
  window_destroy(s_detail_win);
  window_destroy(s_menu.win);
  window_destroy(s_board_list.win);
  window_destroy(s_sec_list.win);
  fonts_unload_custom_font(s_big);
  fonts_unload_custom_font(s_num30);
  fonts_unload_custom_font(s_num20);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
