// Park Ring: a parking timer for Pebble Round 2, made to be read without glasses.
//
// Set:     Up/Down change the time paid for, Select parks (and the phone saves the spot).
// Parked:  Up adds time, Select finds the car, Down sets the garage level and spot number, hold Select ends.
// Find:    an arrow to the car and how far it is. Select ends once you're there.
// Back leaves the timer running. The watch opens the app again for each warning.

#include <pebble.h>
#include "park.h"
#include "glyphs.h"

#define W 260
#define C 130
#define RING_W 12
#define PERSIST_SETTINGS 1
#define PERSIST_PARK 2
#define PERSIST_LAST 3
#define SPOT_WAIT_S 30        // how long the phone gets to find the spot
#define STALE_S 30            // a position older than this is marked old
#define WALK_KEEP_S 600
#define AUTO_CLOSE_MS 90000   // after a warning nobody answered

#ifndef DEFAULT_THEME_MODE
#define DEFAULT_THEME_MODE THEME_DARK
#endif
#include "theme.h"

#define BG    (s_dark ? GColorBlack : GColorWhite)
#define INK   (s_dark ? GColorWhite : GColorBlack)
#define FAINT (s_dark ? GColorDarkGray : GColorLightGray)
#define MUTED (s_dark ? GColorLightGray : GColorDarkGray)
#define GOOD  (s_dark ? GColorMediumSpringGreen : GColorIslamicGreen)

// Settings from the phone. Saved as is, so only add at the end.
static struct { uint8_t feet, warn1, warn2; } s_set = { 0, 15, 5 };

enum { SPOT_NONE, SPOT_WAIT, SPOT_SAVED };
static struct {
  uint8_t active, spot, alerted, floor;
  int32_t start, end;     // end is 0 with no limit
  int32_t total;          // seconds, for the ring
  int32_t spot_asked;
  char place[PLACES + 1];   // the spot's number, "" if not set. Added in 1.1.0; only add after it.
} s_park;

typedef enum { SCR_SET, SCR_RUN, SCR_ADD, SCR_FLOOR, SCR_PLACE, SCR_FIND, SCR_END } Screen;
static Screen s_scr;
static int s_mins = 60;     // set screen
static int s_add;           // add screen
static int s_floor;         // level screen
static char s_place[PLACES + 1];   // spot number screen, padded with spaces
static int s_at;                   // the place being set
static Window *s_win;
static Layer *s_layer;
static AppTimer *s_timer, *s_close_timer, *s_buzz_timer;
static int s_buzz_left;
static GBitmap *s_big, *s_mid, *s_spot;
static GFont s_f56, s_f36, s_f27;
static GPath *s_arrow;

// From the phone.
static int32_t s_dist = -1, s_bearing, s_acc;
static time_t s_pos_at, s_note_until;
static const char *s_note;            // a word on the parked screen for a few seconds
static bool s_js_ready, s_denied;
static int s_cmd, s_cmd_tries;        // waiting to be sent
static AppTimer *s_send_timer;

// From the compass.
static bool s_leaving;                // Back was pressed while the spot was being saved: close once that's done
static bool s_heading_ok;
static int32_t s_heading;

static void dirty(void) { if (s_layer) { layer_mark_dirty(s_layer); } }

static time_t now_s(void) {
#ifdef DEMO
  return 1800000000;
#else
  return time(NULL);
#endif
}

static bool limited(void) { return s_park.end != 0; }
static int level_now(void) {
  return limited() ? park_level(s_park.end - now_s(), s_set.warn1, s_set.warn2) : LV_FINE;
}
static void save_park(void) { persist_write_data(PERSIST_PARK, &s_park, sizeof(s_park)); }

// ---------------------------------------------------------------- drawing

static GColor mix(GColor a, GColor b, int third) {   // a at 0, b at 3
  #define CH(x, y) ((x) + ((int)(y) - (int)(x)) * third / 3)
  return (GColor){ .a = 3, .r = CH(a.r, b.r), .g = CH(a.g, b.g), .b = CH(a.b, b.b) };
  #undef CH
}

// Recolours a digit sheet. The order of its four shades is up to the SDK, so it is looked up once.
static void tint(GBitmap *sheet, uint8_t *shade, bool *known, GColor fg, GColor bg) {
  GColor *pal = gbitmap_get_palette(sheet);
  if (!pal) { return; }
  if (!*known) {
    for (int i = 0; i < 4; i++) { shade[i] = pal[i].r; }
    *known = true;
  }
  for (int i = 0; i < 4; i++) { pal[i] = mix(bg, fg, shade[i]); }
}

static void digits(GContext *ctx, const char *t, bool small, int cy, GColor fg, GColor bg) {
  static uint8_t shade[2][4];
  static bool known[2];
  GBitmap *sheet = small ? s_mid : s_big;
  const Glyph *set = small ? MID : BIG;
  int h = small ? MID_H : BIG_H, w = 0;
  if (!sheet) { return; }
  tint(sheet, shade[small], &known[small], fg, bg);
  for (const char *p = t; *p; p++) {
    const char *g = strchr(GLYPHS, *p);
    if (g) { w += set[g - GLYPHS].w; }
  }
  int x = C - w / 2;
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
  for (const char *p = t; *p; p++) {
    const char *g = strchr(GLYPHS, *p);
    if (!g) { continue; }
    const Glyph *gl = &set[g - GLYPHS];
    gbitmap_set_bounds(sheet, GRect(gl->x, 0, gl->w, h));
    graphics_draw_bitmap_in_rect(ctx, sheet, GRect(x, cy - h / 2, gl->w, h));
    x += gl->w;
  }
}

static int width(const char *t, GFont f) {
  return graphics_text_layout_get_content_size(t, f, GRect(0, 0, 600, 80), GTextOverflowModeTrailingEllipsis,
                                               GTextAlignmentLeft).w;
}

// One centred line. y is the top of the capitals; the box starts above it.
static void line(GContext *ctx, const char *t, GFont f, int y, GColor c) {
  int size = f == s_f56 ? 56 : f == s_f36 ? 36 : 27;
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, t, f, GRect(0, y - size * 3 / 10, W, size * 3 / 2), GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentCenter, NULL);
}

// The big line, or the smaller size when it would touch the ring.
static void low_line(GContext *ctx, const char *t, int y, GColor c) {
  bool big = width(t, s_f36) <= 168;
  line(ctx, t, big ? s_f36 : s_f27, big ? y : y + 3, c);
}

static void ring(GContext *ctx, int32_t part, int32_t whole, GColor on, GColor off) {
  GRect b = GRect(-1, -1, W + 2, W + 2);   // past the edge, so no line of background shows round it
  graphics_context_set_fill_color(ctx, off);
  graphics_fill_radial(ctx, b, GOvalScaleModeFitCircle, RING_W + 1, 0, TRIG_MAX_ANGLE);
  if (part <= 0 || whole <= 0) { return; }
  if (part > whole) { part = whole; }
  // What's left empties clockwise, like a clock hand sweeping the paid time away.
  int32_t gone = TRIG_MAX_ANGLE - (int32_t)((int64_t)TRIG_MAX_ANGLE * part / whole);
  graphics_context_set_fill_color(ctx, on);
  graphics_fill_radial(ctx, b, GOvalScaleModeFitCircle, RING_W + 1, gone, TRIG_MAX_ANGLE);
}

static void shape(GContext *ctx, const GPoint *pts, int n, GPoint at, GColor c) {
  GPathInfo info = { .num_points = n, .points = (GPoint *)pts };
  GPath *p = gpath_create(&info);
  gpath_move_to(p, at);
  graphics_context_set_fill_color(ctx, c);
  gpath_draw_filled(ctx, p);
  gpath_destroy(p);
}

static void bar(GContext *ctx, int x, int y, int w, int h, GColor c) {
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_rect(ctx, GRect(x, y, w, h), 0, GCornerNone);
}

// What each button does, next to the button.
static void hint_plus(GContext *ctx, GPoint p, GColor c) { bar(ctx, p.x - 7, p.y - 2, 14, 4, c); bar(ctx, p.x - 2, p.y - 7, 4, 14, c); }
static void hint_minus(GContext *ctx, GPoint p, GColor c) { bar(ctx, p.x - 7, p.y - 2, 14, 4, c); }
static void hint_ok(GContext *ctx, GPoint p, GColor c) {
  static const GPoint T[] = { { -5, -8 }, { -5, 8 }, { 7, 0 } };
  shape(ctx, T, 3, p, c);
}
static void hint_find(GContext *ctx, GPoint p, GColor c) {
  static const GPoint T[] = { { 0, -9 }, { 7, 8 }, { 0, 4 }, { -7, 8 } };
  shape(ctx, T, 4, p, c);
}
static void hint_floor(GContext *ctx, GPoint p, GColor c) {   // stairs
  bar(ctx, p.x - 8, p.y + 3, 16, 4, c);
  bar(ctx, p.x - 2, p.y - 2, 10, 5, c);
  bar(ctx, p.x + 3, p.y - 7, 5, 5, c);
}

#define H_UP   GPoint(218, 60)
#define H_SEL  GPoint(236, C)
#define H_DOWN GPoint(226, 173)

static void fmt_until(char *b, size_t n, const char *pre, time_t at) {
  char t[8];
  strftime(t, sizeof(t), clock_is_24h_style() ? "%H:%M" : "%I:%M", localtime(&at));
  snprintf(b, n, "%s %s", pre, t[0] == '0' && !clock_is_24h_style() ? t + 1 : t);
}

// The one big number with a word above and a line below. Used by the first three screens.
static void number_screen(GContext *ctx, const Big *b, const char *top, const char *low, GColor fg, GColor bg) {
  line(ctx, top, s_f27, 33, fg);
  digits(ctx, b->num, b->small, 113, fg, bg);
  if (low) { low_line(ctx, low, 180, fg); }
}

static void draw_set(GContext *ctx) {
  char top[16], low[24];
  Big b = park_big(s_mins * 60, false);
  if (s_mins == NO_LIMIT) {
    ring(ctx, 0, 1, GOOD, FAINT);
    line(ctx, "NO", s_f56, 72, INK);
    line(ctx, "LIMIT", s_f56, 122, INK);
    low_line(ctx, "free parking", 180, MUTED);
  } else {
    ring(ctx, 1, 1, GOOD, FAINT);
    snprintf(top, sizeof(top), "PARK %s", b.unit);
    fmt_until(low, sizeof(low), "to", now_s() + s_mins * 60);
    number_screen(ctx, &b, top, low, INK, BG);
  }
  hint_plus(ctx, H_UP, INK);
  if (s_mins) { hint_minus(ctx, H_DOWN, INK); }
  hint_ok(ctx, H_SEL, GOOD);
}

static bool walk_known(void) {
  return s_park.spot == SPOT_SAVED && s_dist >= 0 && now_s() - s_pos_at < WALK_KEEP_S;
}

static void draw_run(GContext *ctx) {
  char top[16], low[24];
  int lv = level_now();
  int32_t left = s_park.end - now_s();
  // The whole screen changes colour, so the state reads even when the number is a blur.
  GColor bg = lv == LV_OVER ? GColorRed : lv ? GColorChromeYellow : BG;
  GColor fg = lv == LV_OVER ? GColorWhite : lv ? GColorBlack : INK;
  if (lv) { bar(ctx, 0, 0, W, W, bg); }
  Big b;
  if (!limited()) {
    b = park_big(now_s() - s_park.start, false);
    ring(ctx, 0, 1, GOOD, FAINT);
    snprintf(top, sizeof(top), "PARKED");
    fmt_until(low, sizeof(low), "from", s_park.start);
  } else if (lv == LV_OVER) {
    b = park_big(-left, false);
    ring(ctx, 0, 1, fg, GColorDarkCandyAppleRed);
    if (left > -60) { snprintf(top, sizeof(top), "TIME UP"); }
    else { snprintf(top, sizeof(top), "%s OVER", b.unit); }
    fmt_until(low, sizeof(low), "since", s_park.end);
  } else {
    b = park_big(left, true);
    ring(ctx, left, s_park.total, lv ? fg : GOOD, lv ? GColorWindsorTan : FAINT);
    snprintf(top, sizeof(top), "%s LEFT", b.unit);
    fmt_until(low, sizeof(low), "to", s_park.end);
  }
  if (s_note && now_s() < s_note_until) { snprintf(low, sizeof(low), "%s", s_note); }
  else if (s_park.spot == SPOT_WAIT) { snprintf(low, sizeof(low), s_leaving ? "Closing soon" : "Saving spot"); }
  else if (lv && walk_known()) { snprintf(low, sizeof(low), "%d min walk", park_walk_min(s_dist)); }
  number_screen(ctx, &b, top, low, fg, bg);
  if (limited()) { hint_plus(ctx, H_UP, fg); }
  hint_find(ctx, H_SEL, fg);
  hint_floor(ctx, H_DOWN, fg);
}

static void draw_add(GContext *ctx) {
  char top[16], low[24];
  Big b = park_big((s_add < 0 ? -s_add : s_add) * 60, false);
  int32_t end = park_extend(s_park.end, now_s(), s_add);
  ring(ctx, 1, 1, GOOD, FAINT);
  snprintf(top, sizeof(top), "%s %s", s_add < 0 ? "LESS" : "ADD", b.unit);
  fmt_until(low, sizeof(low), "to", end);
  number_screen(ctx, &b, top, low, INK, BG);
  hint_plus(ctx, H_UP, INK);
  hint_minus(ctx, H_DOWN, INK);
  hint_ok(ctx, H_SEL, GOOD);
}

static void draw_floor(GContext *ctx) {
  char n[8];
  park_level_name(n, sizeof(n), s_floor);
  ring(ctx, 0, 1, GOOD, FAINT);
  Big b = { .small = false };
  snprintf(b.num, sizeof(b.num), "%s", n);
  number_screen(ctx, &b, "LEVEL", s_floor == 0 ? "not set" : NULL, INK, BG);
  hint_plus(ctx, H_UP, INK);
  hint_minus(ctx, H_DOWN, INK);
  hint_ok(ctx, H_SEL, GOOD);
}

// The spot number, one box for each place. The one being set is filled in.
static void draw_place(GContext *ctx) {
  static uint8_t shade[4];
  static bool known;
  ring(ctx, 0, 1, GOOD, FAINT);
  line(ctx, "SPOT", s_f27, 33, INK);
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
  for (int i = 0; i < PLACES; i++) {
    int x = 31 + i * 50;
    GColor bg = i == s_at ? GOOD : BG, fg = i == s_at ? BG : INK;
    if (i == s_at) { bar(ctx, x, 78, 48, 70, bg); }
    const char *g = s_place[i] == ' ' ? NULL : strchr(SPOT_GLYPHS, s_place[i]);
    if (!g) { bar(ctx, x + 9, 132, 30, 5, i == s_at ? fg : FAINT); continue; }
    if (!s_spot) { continue; }
    const Glyph *gl = &SPOT[g - SPOT_GLYPHS];
    tint(s_spot, shade, &known, fg, bg);
    gbitmap_set_bounds(s_spot, GRect(gl->x, 0, gl->w, SPOT_H));
    graphics_draw_bitmap_in_rect(ctx, s_spot, GRect(x + 24 - gl->w / 2, 113 - SPOT_H / 2, gl->w, SPOT_H));
  }
  bool last = s_at == PLACES - 1 || s_place[s_at] == ' ';
  line(ctx, last ? "Select: done" : "Select: next", s_f27, 184, last ? GOOD : INK);
  hint_plus(ctx, H_UP, INK);
  hint_minus(ctx, H_DOWN, INK);
  hint_ok(ctx, H_SEL, GOOD);
}

static bool near_car(void) {
  int32_t reach = s_acc < 12 ? 12 : s_acc > 25 ? 25 : s_acc;
  return s_dist >= 0 && s_dist <= reach;
}
static bool pos_old(void) { return now_s() - s_pos_at > STALE_S; }

// The level and spot number, as large as fits beside the button hint.
static void where_line(GContext *ctx, const char *t, int y, GColor c) {
  bool big = width(t, s_f56) <= 190;
  line(ctx, t, big ? s_f56 : s_f36, big ? y : y + 7, c);
}

static void draw_find(GContext *ctx) {
  char t[24], where[16];
  bool placed = park_place_text(where, sizeof(where), s_park.floor, s_park.place);
  ring(ctx, 0, 1, GOOD, FAINT);
  if (s_park.spot != SPOT_SAVED) {
    bool wait = s_park.spot == SPOT_WAIT;
    if (placed) {   // no arrow, so what you noted down is the way back
      line(ctx, wait ? "Saving spot" : "No GPS spot", s_f27, 50, INK);
      where_line(ctx, where, 98, INK);
    } else {
      line(ctx, wait ? "Saving" : "No spot", s_f56, 62, INK);
      line(ctx, wait ? "the spot" : "saved", s_f56, 112, INK);
    }
    line(ctx, wait ? "stay by the car" : s_denied ? "Allow location" : "At the car?", s_f27, 172, MUTED);
    if (!wait) { line(ctx, s_denied ? "on your phone" : "Save it", s_f27, 200, s_denied ? MUTED : GOOD); }
    if (!wait) { hint_ok(ctx, H_SEL, GOOD); }
    return;
  }
  if (s_dist < 0) {
    if (placed) {
      line(ctx, "Finding you", s_f27, 56, INK);
      where_line(ctx, where, 104, INK);
    } else {
      line(ctx, "Finding", s_f56, 68, INK);
      line(ctx, "you", s_f56, 118, INK);
    }
    line(ctx, s_denied ? "Allow location" : s_js_ready ? "Keep phone near" : "Needs your phone", s_f27, 182, MUTED);
    return;
  }
  bool old = pos_old();
  if (near_car() && !old) {
    bar(ctx, 0, 0, W, W, GOOD);
    GColor fg = s_dark ? GColorBlack : GColorWhite;
    line(ctx, "HERE", s_f56, placed ? 74 : 104, fg);
    if (placed) { where_line(ctx, where, 130, fg); }
    line(ctx, "Select: done", s_f27, 194, fg);
    hint_ok(ctx, H_SEL, fg);
    return;
  }
  GColor c = old ? MUTED : GOOD;
  if (s_heading_ok) {
    gpath_rotate_to(s_arrow, (s_heading + DEG_TO_TRIGANGLE(s_bearing)) % TRIG_MAX_ANGLE);
    gpath_move_to(s_arrow, GPoint(C, 92));
    graphics_context_set_fill_color(ctx, c);
    gpath_draw_filled(ctx, s_arrow);
  } else {
    // Until the compass knows which way the watch points, the direction in letters.
    static const char *DIR[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    line(ctx, DIR[((s_bearing + 22) / 45) % 8], s_f56, 52, c);
    line(ctx, "Turn your wrist", s_f27, 106, INK);
    line(ctx, "to set the compass", s_f27, 132, MUTED);
  }
  const char *unit;
  park_distance(t, sizeof(t), &unit, s_dist, s_set.feet);
  int wn = width(t, s_f56), wu = width(unit, s_f36), x = C - (wn + 5 + wu) / 2;
  graphics_context_set_text_color(ctx, INK);
  graphics_draw_text(ctx, t, s_f56, GRect(x, 148, wn + 6, 84), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  graphics_draw_text(ctx, unit, s_f36, GRect(x + wn + 5, 168, wu + 6, 54), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  if (old) { snprintf(t, sizeof(t), "%d min old", (int)((now_s() - s_pos_at + 59) / 60)); line(ctx, t, s_f27, 212, INK); }
  else if (placed) {
    snprintf(t, sizeof(t), "%s%s", s_park.place[0] ? "" : "level ", where);
    line(ctx, t, s_f27, 212, INK);
  }
}

static void draw_end(GContext *ctx) {
  ring(ctx, 0, 1, GOOD, FAINT);
  line(ctx, "Back at", s_f56, 66, INK);
  line(ctx, "the car?", s_f56, 116, INK);
  line(ctx, "Select: end", s_f27, 180, GOOD);
  hint_ok(ctx, H_SEL, GOOD);
}

static void draw(Layer *layer, GContext *ctx) {
  graphics_context_set_antialiased(ctx, true);
  bar(ctx, 0, 0, W, W, BG);
  switch (s_scr) {
    case SCR_SET: draw_set(ctx); break;
    case SCR_RUN: draw_run(ctx); break;
    case SCR_ADD: draw_add(ctx); break;
    case SCR_FLOOR: draw_floor(ctx); break;
    case SCR_PLACE: draw_place(ctx); break;
    case SCR_FIND: draw_find(ctx); break;
    case SCR_END: draw_end(ctx); break;
  }
}

// ---------------------------------------------------------------- phone

enum { CMD_NONE, CMD_SAVE, CMD_FIND, CMD_WALK, CMD_STOP, CMD_CLEAR };
enum { MSG_READY = 1, MSG_SPOT, MSG_POS, MSG_NOSPOT, MSG_FAIL };

static void send_now(void *data) {
  s_send_timer = NULL;
  if (s_cmd == CMD_NONE || !s_js_ready) { return; }
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) == APP_MSG_OK) {
    dict_write_int32(it, MESSAGE_KEY_Cmd, s_cmd);
    dict_write_int32(it, MESSAGE_KEY_Sid, s_park.start);
    if (app_message_outbox_send() == APP_MSG_OK) { return; }   // sent() or failed() follows
  }
  if (++s_cmd_tries < 6) { s_send_timer = app_timer_register(1000, send_now, NULL); }
}

static void phone(int cmd) {
#ifndef DEMO
  s_cmd = cmd;
  s_cmd_tries = 0;
  if (!s_send_timer) { send_now(NULL); }
#endif
}

static void outbox_sent(DictionaryIterator *it, void *c) {
  Tuple *t = dict_find(it, MESSAGE_KEY_Cmd);
  if (t && t->value->int32 == s_cmd) { s_cmd = CMD_NONE; }
  else if (s_cmd != CMD_NONE && !s_send_timer) { send_now(NULL); }   // another was asked for meanwhile
}
static void outbox_failed(DictionaryIterator *it, AppMessageResult why, void *c) {
  if (s_cmd != CMD_NONE && ++s_cmd_tries < 6 && !s_send_timer) { s_send_timer = app_timer_register(1500, send_now, NULL); }
}

static void note(const char *t, int secs) { s_note = t; s_note_until = now_s() + secs; }

static void ask_spot(void) {
  s_park.spot = SPOT_WAIT;
  s_park.spot_asked = now_s();
  s_denied = false;
  save_park();
  phone(CMD_SAVE);
}

static void leave_if_asked(void) {
  if (s_leaving && s_scr == SCR_RUN) { window_stack_pop_all(true); }
}

static void spot_failed(void) {
  if (s_park.spot != SPOT_WAIT) { return; }
  s_park.spot = SPOT_NONE;
  save_park();
  note("Spot not saved", 8);
  vibes_short_pulse();
  leave_if_asked();
}

static int32_t number(DictionaryIterator *it, uint32_t key) {
  Tuple *t = dict_find(it, key);
  return t ? t->value->int32 : 0;
}

static void on_phone(DictionaryIterator *it, int type) {
  if (type == MSG_READY) {
    s_js_ready = true;
    if (s_cmd != CMD_NONE) { s_cmd_tries = 0; if (!s_send_timer) { send_now(NULL); } }
    else if (s_park.active) { phone(s_scr == SCR_FIND ? CMD_FIND : CMD_WALK); }   // it may hold a spot we never heard about
    return;
  }
  if (!s_park.active || number(it, MESSAGE_KEY_Sid) != s_park.start) { return; }   // about an earlier parking
  switch (type) {
    case MSG_SPOT:
      if (s_park.spot != SPOT_SAVED) {
        s_park.spot = SPOT_SAVED;
        save_park();
        note("Spot saved", 6);
        vibes_short_pulse();
        if (s_scr == SCR_FIND) { phone(CMD_FIND); }
        leave_if_asked();
      }
      break;
    case MSG_POS:
      if (s_park.spot != SPOT_SAVED) { s_park.spot = SPOT_SAVED; save_park(); }
      s_dist = number(it, MESSAGE_KEY_Dist);
      s_bearing = number(it, MESSAGE_KEY_Bearing);
      s_acc = number(it, MESSAGE_KEY_Acc);
      s_pos_at = now_s();
      s_denied = false;
      break;
    case MSG_NOSPOT:   // the phone app was reinstalled, or it's another phone
      if (s_park.spot == SPOT_SAVED) { s_park.spot = SPOT_NONE; save_park(); }
      break;
    case MSG_FAIL:
      s_denied = number(it, MESSAGE_KEY_Acc) == 1;
      spot_failed();
      break;
  }
}

// ---------------------------------------------------------------- time

static void buzz(int lv) {
#ifndef DEMO
  static const uint32_t SOON[] = { 300, 150, 300 };
  static const uint32_t NOW[] = { 300, 120, 300, 120, 300 };
  static const uint32_t OVER[] = { 800, 200, 800 };
  VibePattern p = lv == LV_SOON ? (VibePattern){ SOON, 3 } : lv == LV_NOW ? (VibePattern){ NOW, 5 } : (VibePattern){ OVER, 3 };
  vibes_enqueue_custom_pattern(p);
  light_enable_interaction();
#endif
}

static void buzz_again(void *data) {
  s_buzz_timer = NULL;
  buzz(level_now());
  if (--s_buzz_left > 0) { s_buzz_timer = app_timer_register(6000, buzz_again, NULL); }
}

static void close_app(void *data) {
  s_close_timer = NULL;
  if (s_scr == SCR_RUN) { window_stack_pop_all(true); }
}

// Any button: seen it, so stop buzzing and stay open.
static void answered(void) {
  if (s_buzz_timer) { app_timer_cancel(s_buzz_timer); s_buzz_timer = NULL; }
  if (s_close_timer) { app_timer_cancel(s_close_timer); s_close_timer = NULL; }
  s_buzz_left = 0;
  s_leaving = false;
}

static void save_place(void) {
  int n = 0;   // the first empty place ends it
  while (n < PLACES && s_place[n] != ' ') { s_park.place[n] = s_place[n]; n++; }
  memset(s_park.place + n, 0, sizeof(s_park.place) - n);
  save_park();
}

static bool s_woken;   // opened by the watch, not by hand

static void check(void) {
  if (!s_park.active) { return; }
  if (s_park.spot == SPOT_WAIT && now_s() - s_park.spot_asked > SPOT_WAIT_S) { spot_failed(); }
  int lv = level_now();
  if (lv <= s_park.alerted) { return; }
  s_park.alerted = lv;
  save_park();
  answered();
  buzz(lv);
  s_buzz_left = 2;
  s_buzz_timer = app_timer_register(6000, buzz_again, NULL);
  // Show the number, unless you're already following the arrow back.
  if (s_scr == SCR_ADD || s_scr == SCR_FLOOR || s_scr == SCR_END) { s_scr = SCR_RUN; }
  if (s_scr == SCR_PLACE) { save_place(); s_scr = SCR_RUN; }   // keep what was typed
  if (s_woken) { s_close_timer = app_timer_register(AUTO_CLOSE_MS, close_app, NULL); }
}

// The watch opens the app at each of these moments. They're set as soon as you park, not when the
// app closes, so a flat phone or a restart doesn't lose them.
static void set_alarms(void) {
#ifndef DEMO
  wakeup_cancel_all();
  if (!s_park.active || !limited()) { return; }
  int32_t now = time(NULL);
  int32_t at[3] = { s_park.end, s_set.warn2 ? s_park.end - s_set.warn2 * 60 : 0,
                    s_set.warn1 ? s_park.end - s_set.warn1 * 60 : 0 };
  for (int i = 0; i < 3; i++) {
    if (at[i] <= now + 1) { continue; }
    // Two wake-ups can't be in the same minute, other apps' included. Early beats late: the app
    // then waits, open, for the right second.
    static const int8_t SHIFT[] = { 0, -30, -60, -90, 30, 60, 90 };
    for (unsigned k = 0; k < ARRAY_LENGTH(SHIFT); k++) {
      if (at[i] + SHIFT[k] > now + 1 && wakeup_schedule(at[i] + SHIFT[k], i, true) >= 0) { break; }
    }
  }
#endif
}
static void on_wakeup(WakeupId id, int32_t cookie) { check(); dirty(); }

static void tick_timer(void *data);
static void reschedule(void) {
  if (s_timer) { app_timer_cancel(s_timer); s_timer = NULL; }
#ifndef DEMO
  if (!s_park.active) { return; }
  time_t s;
  uint16_t ms = time_ms(&s, NULL);
  int32_t left = s_park.end - s, wait = 60;
  if (limited() && left > 0) { wait = left <= 60 ? 1 : left % 60 + 1; }   // the number changes just past each minute
  else if (limited()) { wait = 60 - (-left) % 60; }
  else { wait = 60 - (s - s_park.start) % 60; }
  int32_t warn = limited() && left > s_set.warn1 * 60 ? left - s_set.warn1 * 60 : left > s_set.warn2 * 60 ? left - s_set.warn2 * 60 : left;
  if (limited() && warn > 0 && warn < wait) { wait = warn; }
  if ((s_park.spot == SPOT_WAIT || s_scr == SCR_FIND || s < s_note_until) && wait > 5) { wait = 5; }
  s_timer = app_timer_register(wait * 1000 - ms + 10, tick_timer, NULL);
#endif
}
static void tick_timer(void *data) {
  s_timer = NULL;
  check();
  dirty();
  reschedule();
}

static void on_minute(struct tm *t, TimeUnits u) { theme_tick(); dirty(); }

// ---------------------------------------------------------------- moving between screens

static void on_heading(CompassHeadingData d) {
  s_heading_ok = d.compass_status != CompassStatusDataInvalid;
  s_heading = d.magnetic_heading;
  dirty();
}

static void go(Screen to) {
  bool was_find __attribute__((unused)) = s_scr == SCR_FIND;
  s_scr = to;
#ifndef DEMO
  if (to == SCR_FIND && !was_find) {
    s_heading_ok = false;
    compass_service_set_heading_filter(DEG_TO_TRIGANGLE(5));
    compass_service_subscribe(on_heading);
    if (s_park.spot == SPOT_SAVED) { phone(CMD_FIND); }
  } else if (was_find && to != SCR_FIND) {
    compass_service_unsubscribe();
    if (s_park.spot == SPOT_SAVED && s_park.active) { phone(CMD_STOP); }
  }
#endif
  reschedule();
  dirty();
}

static void park(void) {
  memset(&s_park, 0, sizeof(s_park));
  s_park.active = 1;
  s_park.start = now_s();
  s_park.total = s_mins * 60;
  s_park.end = s_mins ? s_park.start + s_park.total : 0;
  s_park.alerted = level_now();   // a short stay starts inside a warning: no buzz for that
  s_dist = -1;
  persist_write_int(PERSIST_LAST, s_mins);
  set_alarms();
  ask_spot();
  vibes_short_pulse();
  go(SCR_RUN);
}

static void end_parking(void) {
  phone(CMD_CLEAR);
  memset(&s_park, 0, sizeof(s_park));
  s_dist = -1;
  s_note_until = 0;
  save_park();
  set_alarms();
  vibes_short_pulse();
  go(SCR_SET);
}

static void apply_add(void) {
  if (s_add) {
    int32_t now = now_s(), end = park_extend(s_park.end, now, s_add);
    s_park.end = end;
    // A fuller ring for new time; the same ring, less of it, for time taken off.
    if (s_add > 0) { s_park.total = end - now; }
    s_park.alerted = level_now();
    save_park();
    set_alarms();
    vibes_short_pulse();
  }
  go(SCR_RUN);
}

// ---------------------------------------------------------------- buttons

static void change(int dir) {
  if (s_scr == SCR_SET) {
    int n = park_step(s_mins, dir);
    if (n >= 0 && n <= MAX_MINS) { s_mins = n; }
  } else if (s_scr == SCR_ADD) {
    int n = park_step(s_add, dir);
    if (n == 0) { n = park_step(0, dir); }   // straight from +5 to -5
    if (n <= MAX_MINS && (n > 0 || s_park.end + n * 60 > now_s())) { s_add = n; }
  } else if (s_scr == SCR_FLOOR) {
    int n = s_floor + dir;
    if (n >= 0 && n < LEVELS) { s_floor = n; }
  } else if (s_scr == SCR_PLACE) {
    s_place[s_at] = park_place_step(s_at, s_place[s_at], dir);
  }
  dirty();
}

static void up_down(ClickRecognizerRef rec, int dir) {
  static Screen pressed_on;
  answered();
  // Holding a button repeats. A press that opened a screen mustn't go on to change it.
  if (click_number_of_clicks_counted(rec) <= 1) { pressed_on = s_scr; }
  else if (pressed_on != s_scr) { return; }
  if (s_scr != SCR_RUN) { change(dir); return; }
  if (dir > 0 && limited()) { s_add = 30; go(SCR_ADD); }
  else if (dir < 0) { s_floor = s_park.floor ? s_park.floor : 6; go(SCR_FLOOR); }   // starts at ground
}
static void click_up(ClickRecognizerRef r, void *c) { up_down(r, 1); }
static void click_down(ClickRecognizerRef r, void *c) { up_down(r, -1); }

static void click_select(ClickRecognizerRef r, void *c) {
  answered();
  switch (s_scr) {
    case SCR_SET: park(); break;
    case SCR_RUN: go(SCR_FIND); break;
    case SCR_ADD: apply_add(); break;
    case SCR_FLOOR:
      s_park.floor = s_floor;
      save_park();
      for (int i = 0, n = strlen(s_park.place); i < PLACES; i++) { s_place[i] = i < n ? s_park.place[i] : ' '; }
      s_at = 0;
      go(SCR_PLACE);
      break;
    case SCR_PLACE:
      if (s_at < PLACES - 1 && s_place[s_at] != ' ') { s_at++; dirty(); }
      else { save_place(); go(SCR_RUN); }
      break;
    case SCR_FIND:
      if (s_park.spot == SPOT_NONE) { ask_spot(); reschedule(); dirty(); }
      else if (s_park.spot == SPOT_SAVED && near_car() && !pos_old()) { go(SCR_END); }
      break;
    case SCR_END: end_parking(); break;
  }
}

static void hold_select(ClickRecognizerRef r, void *c) {
  answered();
  if (s_scr == SCR_RUN || s_scr == SCR_FIND) { vibes_short_pulse(); go(SCR_END); }
  else if (s_scr == SCR_PLACE) { save_place(); vibes_short_pulse(); go(SCR_RUN); }
}

static void click_back(ClickRecognizerRef r, void *c) {
  bool again = s_leaving;
  answered();
  if (s_scr == SCR_RUN && s_park.spot == SPOT_WAIT && !again) { s_leaving = true; dirty(); }   // a second Back closes now
  else if (s_scr == SCR_SET || s_scr == SCR_RUN) { window_stack_pop_all(true); }
  else if (s_scr == SCR_PLACE) { if (s_at) { s_at--; dirty(); } else { go(SCR_FLOOR); } }
  else { go(SCR_RUN); }
}

static void clicks(void *ctx) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 150, click_up);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 150, click_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, click_select);
  window_single_click_subscribe(BUTTON_ID_BACK, click_back);
  window_long_click_subscribe(BUTTON_ID_SELECT, 700, hold_select, NULL);
}

// ---------------------------------------------------------------- app

static void inbox(DictionaryIterator *it, void *ctx) {
  Tuple *type = dict_find(it, MESSAGE_KEY_Type);
  if (type) {
    on_phone(it, type->value->int32);
  } else {
    theme_received(it);
    bool changed = false;
    theme_setting(it, MESSAGE_KEY_Units, 1, &s_set.feet, &changed);
    theme_setting(it, MESSAGE_KEY_Warn1, 60, &s_set.warn1, &changed);
    theme_setting(it, MESSAGE_KEY_Warn2, 10, &s_set.warn2, &changed);
    if (changed) {
      persist_write_data(PERSIST_SETTINGS, &s_set, sizeof(s_set));
      if (s_park.active) { s_park.alerted = level_now(); save_park(); }
      set_alarms();
    }
  }
  reschedule();
  dirty();
}

#ifdef DEMO
// Every screen in turn: a tap moves to the next. tools/shots.sh takes the pictures.
static void demo_show(int i) {
  int32_t n = now_s();
  s_park = (__typeof__(s_park)){ .active = 1, .spot = SPOT_SAVED, .start = n - 3600, .end = n + 42 * 60 + 5, .total = 5400 };
  s_scr = SCR_RUN;
  s_pos_at = n; s_dist = 240; s_bearing = 50; s_acc = 8; s_heading_ok = true; s_heading = 0;
  switch (i) {
    case 0: s_scr = SCR_SET; s_mins = 90; break;
    case 1: s_scr = SCR_SET; s_mins = 45; break;
    case 2: s_scr = SCR_SET; s_mins = NO_LIMIT; break;
    case 3: break;
    case 4: s_park.end = n + 88 * 60; break;
    case 5: s_park.end = n + 14 * 60 + 9; break;
    case 6: s_park.end = n + 4 * 60 + 9; s_dist = 650; break;
    case 7: s_park.end = n - 8 * 60; s_dist = -1; break;
    case 8: s_scr = SCR_ADD; s_add = 30; break;
    case 9: s_scr = SCR_FLOOR; s_floor = 4; break;
    case 10: s_scr = SCR_FIND; s_park.floor = 4; break;
    case 11: s_scr = SCR_FIND; s_dist = 1250; s_bearing = 250; break;
    case 12: s_scr = SCR_FIND; s_heading_ok = false; break;
    case 13: s_scr = SCR_FIND; s_dist = 6; s_park.floor = 4; break;
    case 14: s_scr = SCR_FIND; s_park.spot = SPOT_NONE; break;
    case 15: s_scr = SCR_END; break;
    case 16: s_park.end = n + 578 * 60; break;                 // widest time
    case 17: s_park.end = 0; s_park.spot = SPOT_WAIT; break;   // no limit, saving
    case 18: s_scr = SCR_FIND; s_pos_at = n - 200; break;
    case 19: s_scr = SCR_FIND; s_dist = -1; break;
    case 20: s_scr = SCR_PLACE; memcpy(s_place, "    ", 4); s_at = 0; break;
    case 21: s_scr = SCR_PLACE; memcpy(s_place, "B14 ", 4); s_at = 2; break;
    case 22: s_scr = SCR_PLACE; memcpy(s_place, "WMQ8", 4); s_at = 3; break;   // widest letters
    case 23: s_scr = SCR_FIND; s_park.floor = 4; strcpy(s_park.place, "B142"); break;
    case 24: s_scr = SCR_FIND; s_park.floor = 4; strcpy(s_park.place, "B142"); s_dist = 6; break;
    case 25: s_scr = SCR_FIND; s_park.floor = 4; strcpy(s_park.place, "B142"); s_dist = -1; break;
    case 26: s_scr = SCR_FIND; s_park.floor = 4; strcpy(s_park.place, "B142"); s_park.spot = SPOT_NONE; break;
    case 27: s_scr = SCR_FIND; s_park.floor = 4; strcpy(s_park.place, "WMWM"); s_dist = 6; break;
    default: break;
  }
  dirty();
}
static void demo_tap(AccelAxisType axis, int32_t dir) { static int i; demo_show(++i); }
#endif

static const GPathInfo ARROW = { 4, (GPoint[]){ { 0, -58 }, { 44, 50 }, { 0, 26 }, { -44, 50 } } };

static void load_saved(void) {
  if (persist_exists(PERSIST_SETTINGS)) { persist_read_data(PERSIST_SETTINGS, &s_set, sizeof(s_set)); }
  if (persist_exists(PERSIST_LAST)) { s_mins = persist_read_int(PERSIST_LAST); }
  if (s_mins < 0 || s_mins > MAX_MINS) { s_mins = 60; }
  int size = persist_get_size(PERSIST_PARK);   // shorter if an older version saved it
  if (size > 0 && size <= (int)sizeof(s_park)) { persist_read_data(PERSIST_PARK, &s_park, sizeof(s_park)); }
  s_park.place[PLACES] = 0;
  if (s_park.floor >= LEVELS) { s_park.floor = 0; }
  s_scr = s_park.active ? SCR_RUN : SCR_SET;
}

static void load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_layer, draw);
  layer_add_child(root, s_layer);
}
static void unload(Window *w) { layer_destroy(s_layer); s_layer = NULL; }

static void init(void) {
  theme_load();
  load_saved();
  s_big = gbitmap_create_with_resource(RESOURCE_ID_BIG);
  s_mid = gbitmap_create_with_resource(RESOURCE_ID_MID);
  s_spot = gbitmap_create_with_resource(RESOURCE_ID_SPOT);
  s_f56 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_56));
  s_f36 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_36));
  s_f27 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_27));
  s_arrow = gpath_create(&ARROW);
  s_woken = launch_reason() == APP_LAUNCH_WAKEUP;

  s_win = window_create();
  window_set_background_color(s_win, BG);
  window_set_click_config_provider(s_win, clicks);
  window_set_window_handlers(s_win, (WindowHandlers){ .load = load, .unload = unload });
  window_stack_push(s_win, false);
  tick_timer_service_subscribe(MINUTE_UNIT, on_minute);
#ifdef DEMO
  accel_tap_service_subscribe(demo_tap);
  demo_show(0);
#else
  wakeup_service_subscribe(on_wakeup);
  app_message_register_inbox_received(inbox);
  app_message_register_outbox_sent(outbox_sent);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(256, 64);
  set_alarms();
  check();
  reschedule();
#endif
}

static void deinit(void) {
#ifndef DEMO
  // Closed before the phone had the spot: the phone side stops with the app.
  if (s_park.active && s_park.spot == SPOT_WAIT) { s_park.spot = SPOT_NONE; save_park(); }
#endif
  window_destroy(s_win);
  gpath_destroy(s_arrow);
  gbitmap_destroy(s_big);
  gbitmap_destroy(s_mid);
  gbitmap_destroy(s_spot);
  fonts_unload_custom_font(s_f56);
  fonts_unload_custom_font(s_f36);
  fonts_unload_custom_font(s_f27);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
