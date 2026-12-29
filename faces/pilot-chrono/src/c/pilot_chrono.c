// Pilot Chrono: an original pilot-chronograph style watch face.
// Matte black dial and bezel, white numerals and batons, teal minute track,
// three configurable subdials (12, 9, 6) and a day/date window at 3.
// No brand names or logos are drawn anywhere.
//
// Battery strategy:
//  * Passive mode (default): redraws once a minute, no seconds hand.
//    Health and battery events only update cached numbers; they never
//    trigger a redraw on their own.
//  * Active mode: a wrist flick (accelerometer tap) switches to once-a-second
//    updates with a central seconds hand for a set number of seconds, then
//    the face drops back to passive.
#include <pebble.h>
#include "look_light.h"

#define SETTINGS_KEY 1
#define ALERTS_KEY 2
#define THEME_KEY 3
#define SETTINGS_VERSION 2

typedef enum {
  DIAL_SECONDS = 0,
  DIAL_STEPS = 1,
  // 2 was heart rate, which the Round 2 can't measure.
  DIAL_BATTERY = 3,
  DIAL_OFF = 4,
  DIAL_ALERTS = 5,
} DialType;

typedef enum {
  ACTIVE_ON_FLICK = 0,
  ACTIVE_ALWAYS = 1,
  ACTIVE_NEVER = 2,
} ActiveMode;

typedef struct {
  uint8_t version;
  uint8_t top_dial;
  uint8_t left_dial;
  uint8_t bottom_dial;
  uint8_t active_mode;
  uint8_t active_seconds;
  bool show_date;
  bool low_battery_passive;
  uint8_t accent_argb;
  uint32_t step_goal;
} Settings;

typedef enum {
  THEME_LIGHT = 0,
  THEME_DARK = 1,
  THEME_AUTO = 2,  // dark between two hours of the day
} ThemeMode;

// CI builds a preview with Auto as the default to photograph both modes.
#ifndef DEFAULT_THEME_MODE
#define DEFAULT_THEME_MODE THEME_DARK
#endif

typedef struct {
  uint8_t mode;
  uint8_t dark_from;
  uint8_t light_from;
} Theme;

static Settings s_settings;
static Theme s_theme;
static bool s_dark = true;

static Window *s_window;
static Layer *s_canvas;
static AppTimer *s_active_timer;
static bool s_active;

static GPath *s_hour_path;
static GPath *s_minute_path;
static GPoint s_hour_pts[5];
static GPoint s_minute_pts[5];
static GPathInfo s_hour_info = { .num_points = 5, .points = s_hour_pts };
static GPathInfo s_minute_info = { .num_points = 5, .points = s_minute_pts };

static GBitmap *s_dial;
static uint8_t s_dial_teal_idx[16];
static GFont s_font_value;
static GFont s_font_label;

static int32_t s_steps;
static BatteryChargeState s_battery;

// Notification indicator. The SDK has no notification-count API yet, so the
// face counts how often a system pop-up (notification, incoming call, alarm)
// covers it. A wrist flick after you are back on the face clears the count.
static int32_t s_alerts;
static time_t s_focus_back_at;
#define ALERT_CLEAR_GRACE_S 3

// ---------------------------------------------------------------- settings

static void prv_default_settings(void) {
  s_settings = (Settings) {
    .version = SETTINGS_VERSION,
    .top_dial = DIAL_ALERTS,
    .left_dial = DIAL_STEPS,
    .bottom_dial = DIAL_SECONDS,
    .active_mode = ACTIVE_ON_FLICK,
    .active_seconds = 15,
    .show_date = true,
    .low_battery_passive = true,
    .accent_argb = GColorTiffanyBlueARGB8,
    .step_goal = 10000,
  };
}

static uint8_t prv_clamp_dial(int32_t v) {
  if (v == 2) { return DIAL_STEPS; }  // the old heart rate choice
  return (v >= DIAL_SECONDS && v <= DIAL_ALERTS) ? (uint8_t)v : DIAL_OFF;
}

static void prv_load_settings(void) {
  prv_default_settings();
  if (persist_exists(SETTINGS_KEY)) {
    Settings stored;
    int read = persist_read_data(SETTINGS_KEY, &stored, sizeof(stored));
    if (read == (int)sizeof(stored) && stored.version == SETTINGS_VERSION) {
      s_settings = stored;
      s_settings.top_dial = prv_clamp_dial(s_settings.top_dial);
      s_settings.left_dial = prv_clamp_dial(s_settings.left_dial);
      s_settings.bottom_dial = prv_clamp_dial(s_settings.bottom_dial);
    }
  }
}

static void prv_save_settings(void) {
  persist_write_data(SETTINGS_KEY, &s_settings, sizeof(s_settings));
}

// The drawing colours for the current mode. Greys swap so they keep their weight.
static GColor prv_bg(void) { return s_dark ? GColorBlack : GColorWhite; }
static GColor prv_ink(void) { return s_dark ? GColorWhite : GColorBlack; }
static GColor prv_ink_faint(void) { return s_dark ? GColorDarkGray : GColorLightGray; }

static GColor prv_accent(void) {
#if defined(PBL_COLOR)
  // An accent the same as the background would vanish, so draw it in ink.
  GColor accent = (GColor) { .argb = s_settings.accent_argb };
  return gcolor_equal(accent, prv_bg()) ? prv_ink() : accent;
#else
  return GColorWhite;
#endif
}

// Clay sends selects and inputs as strings, toggles/sliders/colors as ints.
static int32_t prv_tuple_int(const Tuple *t) {
  if (t->type == TUPLE_CSTRING) {
    return atoi(t->value->cstring);
  }
  switch (t->length) {
    case 1: return t->type == TUPLE_INT ? t->value->int8 : t->value->uint8;
    case 2: return t->type == TUPLE_INT ? t->value->int16 : t->value->uint16;
    default: return t->type == TUPLE_INT ? t->value->int32 : (int32_t)t->value->uint32;
  }
}

// ---------------------------------------------------------------- data

static void prv_update_health(void) {
#if defined(PBL_HEALTH)
  time_t start = time_start_of_today();
  time_t now = time(NULL);
  if (health_service_metric_accessible(HealthMetricStepCount, start, now) &
      HealthServiceAccessibilityMaskAvailable) {
    s_steps = (int32_t)health_service_sum_today(HealthMetricStepCount);
  } else {
    s_steps = -1;
  }
#else
  s_steps = -1;
#endif
}

#if defined(PBL_HEALTH)
static void prv_health_handler(HealthEventType event, void *context) {
  // Only refresh the cached numbers. The next minute (or second) tick
  // picks them up, so health events never cost an extra redraw.
  if (event == HealthEventMovementUpdate || event == HealthEventSignificantUpdate) {
    prv_update_health();
  }
}
#endif

static bool prv_needs_health(void) {
  const uint8_t d[] = { s_settings.top_dial, s_settings.left_dial, s_settings.bottom_dial };
  for (unsigned i = 0; i < ARRAY_LENGTH(d); i++) {
    if (d[i] == DIAL_STEPS) { return true; }
  }
  return false;
}

static bool prv_low_battery(void) {
  return s_settings.low_battery_passive && !s_battery.is_charging &&
         s_battery.charge_percent <= 20;
}

static void prv_battery_handler(BatteryChargeState state) {
  s_battery = state;
  look_light_set_low_battery(prv_low_battery());
}

// ---------------------------------------------------------------- geometry

// Must match tools/render_dials.py, which pre-renders the static dial.
static int16_t prv_screen_radius(GRect b) {
  return (b.size.w < b.size.h ? b.size.w : b.size.h) / 2 - PBL_IF_ROUND_ELSE(0, 2);
}

static int16_t prv_dial_radius(GRect b) {
  int16_t R = prv_screen_radius(b);
  return R - R * 9 / 100;
}

static GPoint prv_polar(GPoint c, int32_t angle, int32_t r) {
  return GPoint(c.x + (int16_t)(sin_lookup(angle) * r / TRIG_MAX_RATIO),
                c.y - (int16_t)(cos_lookup(angle) * r / TRIG_MAX_RATIO));
}

static void prv_build_paths(int16_t r) {
  // Broad sword hands pointing up from the origin; GPath rotates them.
  bool big = r >= 100;
  int16_t hl = r * 52 / 100, hw = big ? 10 : 6;
  int16_t ml = r * 86 / 100, mw = big ? 8 : 5;
  int16_t tail = big ? 12 : 8;

  s_hour_pts[0] = GPoint(0, -hl);
  s_hour_pts[1] = GPoint(hw, -hl + hw * 3);
  s_hour_pts[2] = GPoint(2, tail);
  s_hour_pts[3] = GPoint(-2, tail);
  s_hour_pts[4] = GPoint(-hw, -hl + hw * 3);

  s_minute_pts[0] = GPoint(0, -ml);
  s_minute_pts[1] = GPoint(mw, -ml + mw * 5);
  s_minute_pts[2] = GPoint(2, tail);
  s_minute_pts[3] = GPoint(-2, tail);
  s_minute_pts[4] = GPoint(-mw, -ml + mw * 5);

  if (s_hour_path) { gpath_destroy(s_hour_path); }
  if (s_minute_path) { gpath_destroy(s_minute_path); }
  s_hour_path = gpath_create(&s_hour_info);
  s_minute_path = gpath_create(&s_minute_info);
}

// ---------------------------------------------------------------- dial bitmap

// The pre-rendered dial uses pure teal (00AAAA) and its half-tone (005555)
// for the minute track; swap both for the chosen accent colour.
static void prv_recolor_dial(void) {
#if defined(PBL_COLOR)
  if (!s_dial) { return; }
  GBitmapFormat fmt = gbitmap_get_format(s_dial);
  int n = fmt == GBitmapFormat1BitPalette ? 2 : fmt == GBitmapFormat2BitPalette ? 4
        : fmt == GBitmapFormat4BitPalette ? 16 : 0;
  GColor *pal = gbitmap_get_palette(s_dial);
  if (!pal || n == 0) { return; }
  GColor accent = prv_accent();
  uint8_t ar = (accent.argb >> 4) & 3, ag = (accent.argb >> 2) & 3, ab = accent.argb & 3;
  // Half-way between the accent and the background.
  int up = s_dark ? 0 : 3;
  GColor dim = (GColor) { .argb = (uint8_t)(0xC0 | (((ar + up) / 2) << 4) | (((ag + up) / 2) << 2) | ((ab + up) / 2)) };
  for (int i = 0; i < n; i++) {
    if (s_dial_teal_idx[i] == 1) { pal[i] = accent; }
    else if (s_dial_teal_idx[i] == 2) { pal[i] = dim; }
  }
#endif
}

static void prv_load_dial(void) {
  s_dial = gbitmap_create_with_resource(s_dark ? RESOURCE_ID_DIAL : RESOURCE_ID_DIAL_LIGHT);
#if defined(PBL_COLOR)
  memset(s_dial_teal_idx, 0, sizeof(s_dial_teal_idx));
  GColor *pal = s_dial ? gbitmap_get_palette(s_dial) : NULL;
  if (pal) {
    GBitmapFormat fmt = gbitmap_get_format(s_dial);
    int n = fmt == GBitmapFormat2BitPalette ? 4 : fmt == GBitmapFormat4BitPalette ? 16 : 2;
    for (int i = 0; i < n; i++) {
      uint8_t rgb = pal[i].argb & 0x3F;
      if (rgb == (GColorTiffanyBlue.argb & 0x3F)) { s_dial_teal_idx[i] = 1; }
      else if (rgb == (GColorMidnightGreen.argb & 0x3F)) { s_dial_teal_idx[i] = 2; }
    }
  }
  prv_recolor_dial();
#endif
}

// ---------------------------------------------------------------- theme

// Kept apart from Settings so that updating from an older version does not
// reset the user's other choices.
static void prv_load_theme(void) {
  s_theme = (Theme) { .mode = DEFAULT_THEME_MODE, .dark_from = 19, .light_from = 7 };
  Theme stored;
  if (persist_read_data(THEME_KEY, &stored, sizeof(stored)) == (int)sizeof(stored) &&
      stored.mode <= THEME_AUTO && stored.dark_from < 24 && stored.light_from < 24) {
    s_theme = stored;
  }
}

static bool prv_want_dark(void) {
  if (s_theme.mode != THEME_AUTO) { return s_theme.mode == THEME_DARK; }
  time_t now = time(NULL);
  int h = localtime(&now)->tm_hour;
  int from = s_theme.dark_from, to = s_theme.light_from;
  // The dark hours usually run past midnight. Equal hours mean never dark.
  return from <= to ? (h >= from && h < to) : (h >= from || h < to);
}

// Swaps the dial picture when the mode changes. Only one is held in memory.
static void prv_apply_theme(void) {
  bool dark = prv_want_dark();
  if (s_dial && dark == s_dark) { return; }
  s_dark = dark;
  if (s_dial) { gbitmap_destroy(s_dial); }
  prv_load_dial();
  window_set_background_color(s_window, prv_bg());
  layer_mark_dirty(s_canvas);
}

static bool prv_theme_received(DictionaryIterator *iter) {
  bool changed = false;
  Tuple *t;
  if ((t = dict_find(iter, MESSAGE_KEY_ThemeMode))) {
    int32_t v = prv_tuple_int(t);
    s_theme.mode = (v >= 0 && v <= THEME_AUTO) ? (uint8_t)v : THEME_DARK;
    changed = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_DarkFrom))) {
    int32_t v = prv_tuple_int(t);
    s_theme.dark_from = (v >= 0 && v < 24) ? (uint8_t)v : 19;
    changed = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_LightFrom))) {
    int32_t v = prv_tuple_int(t);
    s_theme.light_from = (v >= 0 && v < 24) ? (uint8_t)v : 7;
    changed = true;
  }
  if (changed) {
    persist_write_data(THEME_KEY, &s_theme, sizeof(s_theme));
    prv_apply_theme();
  }
  return changed;
}

// ---------------------------------------------------------------- drawing

static void prv_draw_small_text(GContext *ctx, const char *txt, GFont f, GPoint p, int16_t w,
                                int16_t size) {
  // Barlow's digits sit about 0.62 of the font size below the box top.
  graphics_draw_text(ctx, txt, f, GRect(p.x - w / 2, p.y - size * 62 / 100, w, size + 6),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

static void prv_draw_subdial(GContext *ctx, GPoint c, int16_t sr, DialType type,
                             struct tm *t, bool big) {
  if (type == DIAL_OFF) {
    // Hide the pre-rendered ring.
    graphics_context_set_fill_color(ctx, prv_bg());
    graphics_fill_circle(ctx, c, sr + 2);
    return;
  }
  GColor accent = prv_accent();

  // fraction in 1/1000, -1 means "no reading"
  int32_t frac = -1;
  char value[12] = "--";
  const char *label = "";
  switch (type) {
    case DIAL_SECONDS:
      if (s_active) { frac = t->tm_sec * 1000 / 60; }
      break;
    case DIAL_STEPS:
      label = "STEPS";
      if (s_steps >= 0) {
        int32_t goal = s_settings.step_goal ? (int32_t)s_settings.step_goal : 10000;
        frac = s_steps * 1000 / goal;
        if (s_steps >= 10000) {
          snprintf(value, sizeof(value), "%d.%dK", (int)(s_steps / 1000), (int)((s_steps % 1000) / 100));
        } else {
          snprintf(value, sizeof(value), "%d", (int)s_steps);
        }
      }
      break;
    case DIAL_ALERTS:
      if (!connection_service_peek_pebble_app_connection()) {
        label = "NO PHONE";
        value[0] = '\0';
      } else {
        label = "ALERTS";
        frac = s_alerts > 10 ? 1000 : s_alerts * 100;
        snprintf(value, sizeof(value), "%d", (int)s_alerts);
      }
      break;
    case DIAL_BATTERY:
      label = s_battery.is_charging ? "CHG" : "BATT";
      frac = s_battery.charge_percent * 10;
      snprintf(value, sizeof(value), "%d%%", s_battery.charge_percent);
      break;
    default:
      break;
  }
  if (frac > 1000) { frac = 1000; }
  if (frac < 0 && frac != -1) { frac = 0; }

  int16_t vs = big ? 18 : 14, ls = big ? 12 : 10;
  if (type == DIAL_SECONDS) {
    // Running-seconds scale like a chronograph's small seconds.
    graphics_context_set_text_color(ctx, prv_ink());
    static const char *nums[] = { "60", "20", "40" };
    for (int i = 0; i < 3; i++) {
      // Small screens use the label font so "40" and "20" don't touch.
      GPoint p = prv_polar(c, TRIG_MAX_ANGLE * i / 3, sr * (big ? 54 : 58) / 100);
      prv_draw_small_text(ctx, nums[i], big ? s_font_value : s_font_label, p, sr, big ? vs : ls);
    }
  } else {
    if (frac > 0) {
      // Progress arc just inside the ring.
      GRect ring = GRect(c.x - sr + 1, c.y - sr + 1, sr * 2 - 1, sr * 2 - 1);
      graphics_context_set_fill_color(ctx, accent);
      graphics_fill_radial(ctx, ring, GOvalScaleModeFitCircle, big ? 3 : 2, 0,
                           TRIG_MAX_ANGLE * frac / 1000);
    }
  }

  // Subdial hand: teal for running seconds, white for the others. Drawn
  // before the numbers so they stay readable.
  if (frac >= 0) {
    int32_t a = TRIG_MAX_ANGLE * frac / 1000;
    GColor hc = type == DIAL_SECONDS ? accent : prv_ink();
    graphics_context_set_stroke_color(ctx, hc);
    graphics_context_set_stroke_width(ctx, big ? 3 : 2);
    graphics_draw_line(ctx, c, prv_polar(c, a, sr - (big ? 8 : 5)));
    graphics_context_set_fill_color(ctx, hc);
    graphics_fill_circle(ctx, c, big ? 3 : 2);
  }

  if (type != DIAL_SECONDS) {
    graphics_context_set_text_color(ctx, accent);
    prv_draw_small_text(ctx, label, s_font_label, GPoint(c.x, c.y - sr * 42 / 100), sr * 2, ls);
    graphics_context_set_text_color(ctx, prv_ink());
    prv_draw_small_text(ctx, value, s_font_value, GPoint(c.x, c.y + sr * 42 / 100), sr * 2, vs);
  }
}

static void prv_date_boxes(GPoint c, int16_t r, GRect *day_box, GRect *num_box) {
  bool big = r >= 100;
  int16_t h = big ? 24 : 17, dw = big ? 40 : 28, nw = big ? 26 : 18, gap = 2;
  int16_t total = dw + gap + nw;
  int16_t cx = c.x + r * 50 / 100;
  *day_box = GRect(cx - total / 2, c.y - h / 2, dw, h);
  *num_box = GRect(day_box->origin.x + dw + gap, c.y - h / 2, nw, h);
}

static void prv_draw_date(GContext *ctx, GPoint c, int16_t r, struct tm *t) {
  GRect boxes[2];
  prv_date_boxes(c, r, &boxes[0], &boxes[1]);
  if (!s_settings.show_date) {
    graphics_context_set_fill_color(ctx, prv_bg());
    graphics_fill_rect(ctx, GRect(boxes[0].origin.x - 1, boxes[0].origin.y - 1,
                                  boxes[1].origin.x + boxes[1].size.w - boxes[0].origin.x + 2,
                                  boxes[0].size.h + 2), 0, GCornerNone);
    return;
  }
  char day[4], date[3];
  strftime(day, sizeof(day), "%a", t);
  for (int i = 0; day[i]; i++) {
    if (day[i] >= 'a' && day[i] <= 'z') { day[i] -= 32; }
  }
  strftime(date, sizeof(date), "%d", t);
  int16_t size = r >= 100 ? 18 : 14;
  graphics_context_set_text_color(ctx, prv_accent());
  const char *txt[] = { day, date };
  for (int i = 0; i < 2; i++) {
    GPoint mid = GPoint(boxes[i].origin.x + boxes[i].size.w / 2, boxes[i].origin.y + boxes[i].size.h / 2);
    prv_draw_small_text(ctx, txt[i], s_font_value, mid, boxes[i].size.w + 4, size);
  }
}

static void prv_draw_hand(GContext *ctx, GPath *path, GPoint c, int32_t angle) {
  gpath_move_to(path, c);
  gpath_rotate_to(path, angle);
  graphics_context_set_fill_color(ctx, prv_ink());
  gpath_draw_filled(ctx, path);
  // Filled paths are not anti-aliased; an anti-aliased outline in the same
  // colour smooths the edges.
  graphics_context_set_stroke_color(ctx, prv_ink());
  graphics_context_set_stroke_width(ctx, 1);
  gpath_draw_outline(ctx, path);
}

static void prv_canvas_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  GPoint c = grect_center_point(&b);
  int16_t r = prv_dial_radius(b);
  bool big = r >= 100;

  time_t now = time(NULL);
  struct tm *t = localtime(&now);

  graphics_context_set_antialiased(ctx, true);
  if (s_dial) {
    graphics_context_set_compositing_mode(ctx, GCompOpAssign);
    graphics_draw_bitmap_in_rect(ctx, s_dial, b);
  } else {
    graphics_context_set_fill_color(ctx, prv_bg());
    graphics_fill_rect(ctx, b, 0, GCornerNone);
  }

  int16_t off = r * 41 / 100;
  int16_t sr = r * 26 / 100;
  prv_draw_subdial(ctx, GPoint(c.x, c.y - off), sr, s_settings.top_dial, t, big);
  prv_draw_subdial(ctx, GPoint(c.x - off, c.y), sr, s_settings.left_dial, t, big);
  prv_draw_subdial(ctx, GPoint(c.x, c.y + off), sr, s_settings.bottom_dial, t, big);
  prv_draw_date(ctx, c, r, t);

  int32_t min_angle = TRIG_MAX_ANGLE * (t->tm_min * 60 + (s_active ? t->tm_sec : 0)) / 3600;
  int32_t hour_angle = TRIG_MAX_ANGLE * ((t->tm_hour % 12) * 60 + t->tm_min) / 720;
  prv_draw_hand(ctx, s_hour_path, c, hour_angle);
  prv_draw_hand(ctx, s_minute_path, c, min_angle);

  if (s_active) {
    // Central seconds hand: thin white with a teal tip and counterweight.
    int32_t sa = TRIG_MAX_ANGLE * t->tm_sec / 60;
    GPoint tail = prv_polar(c, sa + TRIG_MAX_ANGLE / 2, big ? 20 : 14);
    GPoint tip = prv_polar(c, sa, r - 4);
    GPoint mid = prv_polar(c, sa, (r - 4) * 72 / 100);
    graphics_context_set_stroke_width(ctx, 2);
    graphics_context_set_stroke_color(ctx, prv_ink());
    graphics_draw_line(ctx, tail, mid);
    graphics_context_set_stroke_color(ctx, prv_accent());
    graphics_context_set_stroke_width(ctx, big ? 3 : 2);
    graphics_draw_line(ctx, mid, tip);
  }

  graphics_context_set_fill_color(ctx, prv_ink_faint());
  graphics_fill_circle(ctx, c, big ? 6 : 4);
  graphics_context_set_fill_color(ctx, prv_bg());
  graphics_fill_circle(ctx, c, big ? 2 : 1);
}

// ---------------------------------------------------------------- alerts

static void prv_save_alerts(void) {
  persist_write_int(ALERTS_KEY, s_alerts);
}

static void prv_focus_handler(bool in_focus) {
  if (!in_focus) {
    // A notification or call pop-up just covered the face.
    s_alerts++;
    prv_save_alerts();
  } else {
    s_focus_back_at = time(NULL);
    layer_mark_dirty(s_canvas);
  }
}

static void prv_connection_handler(bool connected) {
  layer_mark_dirty(s_canvas);
}

// ---------------------------------------------------------------- modes

static void prv_tick_handler(struct tm *tick_time, TimeUnits changed) {
  prv_apply_theme();  // every tick, so a clock or time zone change is noticed too
  if (changed & MINUTE_UNIT) { look_light_minute(); }
  if (!s_active && (changed & HOUR_UNIT)) {
    prv_update_health();  // cheap safety refresh in case events were missed
  }
  layer_mark_dirty(s_canvas);
}

static bool prv_active_allowed(void) {
  return s_settings.active_mode != ACTIVE_NEVER && !prv_low_battery();
}

static void prv_set_active(bool active) {
  if (active == s_active) { return; }
  s_active = active;
  tick_timer_service_unsubscribe();
  tick_timer_service_subscribe(active ? SECOND_UNIT : MINUTE_UNIT, prv_tick_handler);
  layer_mark_dirty(s_canvas);
}

static void prv_active_timeout(void *data) {
  s_active_timer = NULL;
  if (s_settings.active_mode != ACTIVE_ALWAYS || !prv_active_allowed()) {
    prv_set_active(false);
  }
}

static void prv_apply_mode(void) {
  if (s_active_timer) {
    app_timer_cancel(s_active_timer);
    s_active_timer = NULL;
  }
  bool want = s_settings.active_mode == ACTIVE_ALWAYS && prv_active_allowed();
  s_active = !want;  // force prv_set_active to (re)subscribe
  prv_set_active(want);
}

static void prv_tap_handler(AccelAxisType axis, int32_t direction) {
  look_light_tap();
  // A flick shortly after a pop-up closes is usually the same glance; later
  // flicks mean you have looked at the face, so clear the indicator.
  if (s_alerts && time(NULL) - s_focus_back_at >= ALERT_CLEAR_GRACE_S) {
    s_alerts = 0;
    prv_save_alerts();
    layer_mark_dirty(s_canvas);
  }
  if (s_settings.active_mode != ACTIVE_ON_FLICK || !prv_active_allowed()) { return; }
  prv_update_health();
  prv_set_active(true);
  uint32_t ms = (uint32_t)(s_settings.active_seconds ? s_settings.active_seconds : 15) * 1000;
  if (s_active_timer && app_timer_reschedule(s_active_timer, ms)) { return; }
  s_active_timer = app_timer_register(ms, prv_active_timeout, NULL);
}

static void prv_subscribe_health(void) {
#if defined(PBL_HEALTH)
  health_service_events_unsubscribe();
  if (prv_needs_health()) {
    health_service_events_subscribe(prv_health_handler, NULL);
  }
#endif
  prv_update_health();
}

// ---------------------------------------------------------------- settings inbox

static void prv_inbox_received(DictionaryIterator *iter, void *context) {
  prv_theme_received(iter);
  Tuple *t;
  if ((t = dict_find(iter, MESSAGE_KEY_TopDial))) { s_settings.top_dial = prv_clamp_dial(prv_tuple_int(t)); }
  if ((t = dict_find(iter, MESSAGE_KEY_LeftDial))) { s_settings.left_dial = prv_clamp_dial(prv_tuple_int(t)); }
  if ((t = dict_find(iter, MESSAGE_KEY_BottomDial))) { s_settings.bottom_dial = prv_clamp_dial(prv_tuple_int(t)); }
  if ((t = dict_find(iter, MESSAGE_KEY_ActiveMode))) {
    int32_t v = prv_tuple_int(t);
    s_settings.active_mode = (v >= 0 && v <= ACTIVE_NEVER) ? (uint8_t)v : ACTIVE_ON_FLICK;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_ActiveSeconds))) {
    int32_t v = prv_tuple_int(t);
    s_settings.active_seconds = (uint8_t)(v < 5 ? 5 : (v > 60 ? 60 : v));
  }
  if ((t = dict_find(iter, MESSAGE_KEY_StepGoal))) {
    int32_t v = prv_tuple_int(t);
    s_settings.step_goal = (uint32_t)(v < 1000 ? 1000 : (v > 50000 ? 50000 : v));
  }
  if ((t = dict_find(iter, MESSAGE_KEY_ShowDate))) { s_settings.show_date = prv_tuple_int(t) != 0; }
  if ((t = dict_find(iter, MESSAGE_KEY_LowBatteryPassive))) { s_settings.low_battery_passive = prv_tuple_int(t) != 0; }
  if ((t = dict_find(iter, MESSAGE_KEY_LookToLight))) { look_light_set_enabled(prv_tuple_int(t) != 0); }
  if ((t = dict_find(iter, MESSAGE_KEY_AccentColor))) {
    s_settings.accent_argb = GColorFromHEX(prv_tuple_int(t)).argb;
  }
  prv_save_settings();
  look_light_set_low_battery(prv_low_battery());
  prv_recolor_dial();
  prv_subscribe_health();
  prv_apply_mode();
  layer_mark_dirty(s_canvas);
}

// ---------------------------------------------------------------- lifecycle

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect b = layer_get_bounds(root);
  int16_t r = prv_dial_radius(b);
  bool big = r >= 100;
  prv_build_paths(r);
  s_font_value = fonts_load_custom_font(resource_get_handle(
      big ? RESOURCE_ID_FONT_BARLOW_18 : RESOURCE_ID_FONT_BARLOW_14));
  s_font_label = fonts_load_custom_font(resource_get_handle(
      big ? RESOURCE_ID_FONT_BARLOW_LABEL_12 : RESOURCE_ID_FONT_BARLOW_LABEL_10));
  s_canvas = layer_create(b);
  layer_set_update_proc(s_canvas, prv_canvas_update);
  layer_add_child(root, s_canvas);
  prv_apply_theme();
}

static void prv_window_unload(Window *window) {
  layer_destroy(s_canvas);
  gpath_destroy(s_hour_path);
  gpath_destroy(s_minute_path);
  s_hour_path = s_minute_path = NULL;
  if (s_dial) { gbitmap_destroy(s_dial); s_dial = NULL; }
  fonts_unload_custom_font(s_font_value);
  fonts_unload_custom_font(s_font_label);
}

static void prv_init(void) {
  prv_load_settings();
  prv_load_theme();
  s_battery = battery_state_service_peek();

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = prv_window_load,
    .unload = prv_window_unload,
  });
  window_stack_push(s_window, false);

  battery_state_service_subscribe(prv_battery_handler);
  s_alerts = persist_exists(ALERTS_KEY) ? persist_read_int(ALERTS_KEY) : 0;
  app_focus_service_subscribe(prv_focus_handler);
  connection_service_subscribe((ConnectionHandlers) {
    .pebble_app_connection_handler = prv_connection_handler,
  });
  accel_tap_service_subscribe(prv_tap_handler);
  look_light_init(prv_low_battery());
  prv_subscribe_health();
  prv_apply_mode();

  app_message_register_inbox_received(prv_inbox_received);
  app_message_open(256, 64);
}

static void prv_deinit(void) {
  tick_timer_service_unsubscribe();
  accel_tap_service_unsubscribe();
  look_light_deinit();
  battery_state_service_unsubscribe();
  app_focus_service_unsubscribe();
  connection_service_unsubscribe();
#if defined(PBL_HEALTH)
  health_service_events_unsubscribe();
#endif
  window_destroy(s_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
