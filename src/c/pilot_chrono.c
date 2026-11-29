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

#define SETTINGS_KEY 1
#define ALERTS_KEY 2
#define SETTINGS_VERSION 2

typedef enum {
  DIAL_SECONDS = 0,
  DIAL_STEPS = 1,
  DIAL_HEART = 2,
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

static Settings s_settings;

static Window *s_window;
static Layer *s_canvas;
static AppTimer *s_active_timer;
static bool s_active;

static GPath *s_hour_path;
static GPath *s_minute_path;
static GPath *s_triangle_path;
static GPoint s_hour_pts[5];
static GPoint s_minute_pts[5];
static GPoint s_triangle_pts[3];
static GPathInfo s_hour_info = { .num_points = 5, .points = s_hour_pts };
static GPathInfo s_minute_info = { .num_points = 5, .points = s_minute_pts };
static GPathInfo s_triangle_info = { .num_points = 3, .points = s_triangle_pts };

static int32_t s_steps;
static int32_t s_heart_bpm;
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
    .left_dial = DIAL_HEART,
    .bottom_dial = DIAL_SECONDS,
    .active_mode = ACTIVE_ON_FLICK,
    .active_seconds = 15,
    .show_date = true,
    .low_battery_passive = true,
    .accent_argb = GColorTiffanyBlueARGB8,
    .step_goal = 10000,
  };
}

static void prv_load_settings(void) {
  prv_default_settings();
  if (persist_exists(SETTINGS_KEY)) {
    Settings stored;
    int read = persist_read_data(SETTINGS_KEY, &stored, sizeof(stored));
    if (read == (int)sizeof(stored) && stored.version == SETTINGS_VERSION) {
      s_settings = stored;
    }
  }
}

static void prv_save_settings(void) {
  persist_write_data(SETTINGS_KEY, &s_settings, sizeof(s_settings));
}

static GColor prv_accent(void) {
#if defined(PBL_COLOR)
  return (GColor) { .argb = s_settings.accent_argb };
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

static uint8_t prv_clamp_dial(int32_t v) {
  return (v >= DIAL_SECONDS && v <= DIAL_ALERTS) ? (uint8_t)v : DIAL_OFF;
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
  HealthValue bpm = health_service_peek_current_value(HealthMetricHeartRateBPM);
  s_heart_bpm = bpm > 0 ? (int32_t)bpm : -1;
#else
  s_steps = -1;
  s_heart_bpm = -1;
#endif
}

#if defined(PBL_HEALTH)
static void prv_health_handler(HealthEventType event, void *context) {
  // Only refresh the cached numbers. The next minute (or second) tick
  // picks them up, so health events never cost an extra redraw.
  if (event == HealthEventMovementUpdate || event == HealthEventHeartRateUpdate ||
      event == HealthEventSignificantUpdate) {
    prv_update_health();
  }
}
#endif

static bool prv_needs_health(void) {
  const uint8_t d[] = { s_settings.top_dial, s_settings.left_dial, s_settings.bottom_dial };
  for (unsigned i = 0; i < ARRAY_LENGTH(d); i++) {
    if (d[i] == DIAL_STEPS || d[i] == DIAL_HEART) { return true; }
  }
  return false;
}

static void prv_battery_handler(BatteryChargeState state) {
  s_battery = state;
}

// ---------------------------------------------------------------- geometry

#define GREY_LINE PBL_IF_COLOR_ELSE(GColorDarkGray, GColorWhite)
#define SILVER PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite)

static int16_t prv_screen_radius(GRect b) {
  return (b.size.w < b.size.h ? b.size.w : b.size.h) / 2 - PBL_IF_ROUND_ELSE(0, 2);
}

// Radius of the dial itself, inside the black bezel ring.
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

  // Pilot-style index triangle at 12, pointing to the centre.
  int16_t tw = big ? 9 : 6, th = big ? 17 : 12, top = r - 3;
  s_triangle_pts[0] = GPoint(-tw, -top);
  s_triangle_pts[1] = GPoint(tw, -top);
  s_triangle_pts[2] = GPoint(0, -top + th);

  if (s_hour_path) { gpath_destroy(s_hour_path); }
  if (s_minute_path) { gpath_destroy(s_minute_path); }
  if (s_triangle_path) { gpath_destroy(s_triangle_path); }
  s_hour_path = gpath_create(&s_hour_info);
  s_minute_path = gpath_create(&s_minute_info);
  s_triangle_path = gpath_create(&s_triangle_info);
}

// ---------------------------------------------------------------- drawing

static void prv_draw_bezel(GContext *ctx, GPoint c, int16_t R, int16_t r) {
  // Plain black bezel with a fine scale; no tachymeter text.
  graphics_context_set_stroke_color(ctx, SILVER);
  graphics_context_set_stroke_width(ctx, 1);
  for (int i = 0; i < 60; i++) {
    if (i % 5 == 0) { continue; }
    int32_t a = TRIG_MAX_ANGLE * i / 60;
    graphics_draw_line(ctx, prv_polar(c, a, R - 3), prv_polar(c, a, R - 5));
  }
  graphics_context_set_stroke_color(ctx, GColorWhite);
  graphics_context_set_stroke_width(ctx, 2);
  for (int i = 0; i < 12; i++) {
    int32_t a = TRIG_MAX_ANGLE * i / 12;
    graphics_draw_line(ctx, prv_polar(c, a, R - 2), prv_polar(c, a, R - 6));
  }
  graphics_context_set_stroke_color(ctx, GREY_LINE);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_circle(ctx, c, r + 1);
}

static void prv_draw_track(GContext *ctx, GPoint c, int16_t r) {
  bool big = r >= 100;
  GColor accent = prv_accent();
  // Teal minute track.
  graphics_context_set_stroke_color(ctx, accent);
  graphics_context_set_stroke_width(ctx, 1);
  for (int i = 0; i < 60; i++) {
    if (i % 5 == 0) { continue; }
    int32_t a = TRIG_MAX_ANGLE * i / 60;
    graphics_draw_line(ctx, prv_polar(c, a, r - 2), prv_polar(c, a, r - (big ? 8 : 5)));
  }
  // White hour batons; longer at 3, 6 and 9.
  graphics_context_set_stroke_color(ctx, GColorWhite);
  graphics_context_set_stroke_width(ctx, big ? 4 : 3);
  for (int h = 1; h < 12; h++) {
    int32_t a = TRIG_MAX_ANGLE * h / 12;
    int16_t len = (h % 3 == 0) ? (big ? 18 : 12) : (big ? 11 : 7);
    graphics_draw_line(ctx, prv_polar(c, a, r - 3), prv_polar(c, a, r - 3 - len));
  }

  gpath_move_to(s_triangle_path, c);
  gpath_rotate_to(s_triangle_path, 0);
  graphics_context_set_fill_color(ctx, GColorWhite);
  gpath_draw_filled(ctx, s_triangle_path);
  // The two dots flanking the triangle, a classic flieger detail.
  int16_t dot_r = big ? 3 : 2;
  int32_t off = TRIG_MAX_ANGLE * 18 / 1000;
  graphics_fill_circle(ctx, prv_polar(c, off, r - 7), dot_r);
  graphics_fill_circle(ctx, prv_polar(c, TRIG_MAX_ANGLE - off, r - 7), dot_r);
}

static void prv_draw_numerals(GContext *ctx, GPoint c, int16_t r) {
  bool big = r >= 100;
  GFont font = fonts_get_system_font(big ? FONT_KEY_BITHAM_30_BLACK : FONT_KEY_GOTHIC_18_BOLD);
  int16_t box = big ? 40 : 24;
  int16_t nr = r - (big ? 36 : 24);
  graphics_context_set_text_color(ctx, GColorWhite);
  static const char *labels[] = { "", "1", "2", "", "4", "5", "", "7", "8", "", "10", "11" };
  for (int h = 1; h < 12; h++) {
    if (labels[h][0] == '\0') { continue; }  // 3, 6, 9 make room for the subdials/date
    GPoint p = prv_polar(c, TRIG_MAX_ANGLE * h / 12, nr);
    // Glyphs sit low in their box; lift them so they look centred.
    GRect rect = GRect(p.x - box / 2, p.y - box / 2 - (big ? 6 : 5), box, box);
    graphics_draw_text(ctx, labels[h], font, rect, GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  }
}

static void prv_draw_small_text(GContext *ctx, const char *txt, GFont f, GPoint p, int16_t w,
                                int16_t h) {
  graphics_draw_text(ctx, txt, f, GRect(p.x - w / 2, p.y - h / 2, w, h + 4),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

static void prv_draw_subdial(GContext *ctx, GPoint c, int16_t sr, DialType type,
                             struct tm *t, bool big) {
  if (type == DIAL_OFF) { return; }
  GColor accent = prv_accent();

  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_circle(ctx, c, sr);
#if defined(PBL_COLOR)
  // Fine concentric rings suggest a guilloché subdial.
  graphics_context_set_stroke_color(ctx, GColorDarkGray);
  graphics_context_set_stroke_width(ctx, 1);
  for (int16_t rr = sr * 30 / 100; rr < sr * 70 / 100; rr += 4) {
    graphics_draw_circle(ctx, c, rr);
  }
#endif
  graphics_context_set_stroke_color(ctx, GREY_LINE);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_circle(ctx, c, sr);

  graphics_context_set_stroke_color(ctx, GColorWhite);
  for (int i = 0; i < 12; i++) {
    int32_t a = TRIG_MAX_ANGLE * i / 12;
    bool major = (i % 3) == 0;
    graphics_context_set_stroke_width(ctx, major && big ? 2 : 1);
    graphics_draw_line(ctx, prv_polar(c, a, sr - 2), prv_polar(c, a, sr - (major ? (big ? 7 : 5) : (big ? 4 : 3))));
  }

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
          snprintf(value, sizeof(value), "%d.%dk", (int)(s_steps / 1000), (int)((s_steps % 1000) / 100));
        } else {
          snprintf(value, sizeof(value), "%d", (int)s_steps);
        }
      }
      break;
    case DIAL_HEART:
      label = "BPM";
      if (s_heart_bpm > 0) {
        frac = (s_heart_bpm - 40) * 1000 / (200 - 40);
        snprintf(value, sizeof(value), "%d", (int)s_heart_bpm);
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

  // Subdial hand (drawn before the text so numbers stay readable): teal for running seconds, white for the others.
  if (frac >= 0) {
    int32_t a = TRIG_MAX_ANGLE * frac / 1000;
    GColor hc = type == DIAL_SECONDS ? accent : GColorWhite;
    graphics_context_set_stroke_color(ctx, hc);
    graphics_context_set_stroke_width(ctx, big ? 3 : 2);
    graphics_draw_line(ctx, c, prv_polar(c, a, sr - (big ? 8 : 5)));
    graphics_context_set_fill_color(ctx, hc);
    graphics_fill_circle(ctx, c, big ? 3 : 2);
  }
  GFont small = fonts_get_system_font(big ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14);
  GFont tiny = fonts_get_system_font(big ? FONT_KEY_GOTHIC_14 : FONT_KEY_GOTHIC_09);
  int16_t th = big ? 18 : 14;
  if (type == DIAL_SECONDS) {
    // Running-seconds scale like a chronograph's small seconds.
    graphics_context_set_text_color(ctx, GColorWhite);
    static const char *nums[] = { "60", "20", "40" };
    for (int i = 0; i < 3; i++) {
      GPoint p = prv_polar(c, TRIG_MAX_ANGLE * i / 3, sr * 55 / 100);
      prv_draw_small_text(ctx, nums[i], small, GPoint(p.x, p.y - th / 4), sr, th);
    }
  } else {
    // Progress arc just inside the ring.
    if (frac > 0) {
      GRect ring = GRect(c.x - sr + 1, c.y - sr + 1, sr * 2 - 1, sr * 2 - 1);
      graphics_context_set_fill_color(ctx, accent);
      graphics_fill_radial(ctx, ring, GOvalScaleModeFitCircle, big ? 3 : 2, 0,
                           TRIG_MAX_ANGLE * frac / 1000);
    }
    graphics_context_set_text_color(ctx, accent);
    prv_draw_small_text(ctx, label, tiny, GPoint(c.x, c.y - sr * 45 / 100), sr * 2, th);
    graphics_context_set_text_color(ctx, GColorWhite);
    prv_draw_small_text(ctx, value, small, GPoint(c.x, c.y + sr * 38 / 100), sr * 2, th);
  }

  graphics_context_set_fill_color(ctx, GREY_LINE);
  graphics_fill_circle(ctx, c, 1);
}

static void prv_draw_date(GContext *ctx, GPoint c, int16_t r, struct tm *t) {
  bool big = r >= 100;
  GColor accent = prv_accent();
  char day[4], date[3];
  strftime(day, sizeof(day), "%a", t);
  for (int i = 0; day[i]; i++) {
    if (day[i] >= 'a' && day[i] <= 'z') { day[i] -= 32; }
  }
  strftime(date, sizeof(date), "%d", t);

  int16_t h = big ? 24 : 17, dw = big ? 40 : 28, nw = big ? 26 : 18, gap = 2;
  int16_t total = dw + gap + nw;
  int16_t cx = c.x + r * 50 / 100;
  GRect day_box = GRect(cx - total / 2, c.y - h / 2, dw, h);
  GRect num_box = GRect(day_box.origin.x + dw + gap, c.y - h / 2, nw, h);
  GFont f = fonts_get_system_font(big ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
  int16_t lift = big ? 3 : 2;

  graphics_context_set_stroke_color(ctx, GREY_LINE);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_context_set_text_color(ctx, accent);
  GRect boxes[] = { day_box, num_box };
  const char *txt[] = { day, date };
  for (int i = 0; i < 2; i++) {
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, boxes[i], 0, GCornerNone);
    graphics_draw_rect(ctx, boxes[i]);
    GRect tr = GRect(boxes[i].origin.x, boxes[i].origin.y - lift, boxes[i].size.w, h + 4);
    graphics_draw_text(ctx, txt[i], f, tr, GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  }
}

static void prv_draw_hand(GContext *ctx, GPath *path, GPoint c, int32_t angle) {
  gpath_move_to(path, c);
  gpath_rotate_to(path, angle);
  graphics_context_set_fill_color(ctx, GColorWhite);
  gpath_draw_filled(ctx, path);
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_stroke_width(ctx, 1);
  gpath_draw_outline(ctx, path);
}

static void prv_canvas_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  GPoint c = grect_center_point(&b);
  int16_t R = prv_screen_radius(b);
  int16_t r = prv_dial_radius(b);
  bool big = r >= 100;

  time_t now = time(NULL);
  struct tm *t = localtime(&now);

  graphics_context_set_antialiased(ctx, true);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);

#if !defined(PBL_ROUND)
  graphics_context_set_stroke_color(ctx, GREY_LINE);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_circle(ctx, c, R);
#endif

  prv_draw_bezel(ctx, c, R, r);
  prv_draw_track(ctx, c, r);
  prv_draw_numerals(ctx, c, r);

  int16_t off = r * 41 / 100;
  int16_t sr = r * 26 / 100;
  prv_draw_subdial(ctx, GPoint(c.x, c.y - off), sr, s_settings.top_dial, t, big);
  prv_draw_subdial(ctx, GPoint(c.x - off, c.y), sr, s_settings.left_dial, t, big);
  prv_draw_subdial(ctx, GPoint(c.x, c.y + off), sr, s_settings.bottom_dial, t, big);

  if (s_settings.show_date) {
    prv_draw_date(ctx, c, r, t);
  }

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
    graphics_context_set_stroke_width(ctx, big ? 2 : 1);
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_draw_line(ctx, tail, mid);
    graphics_context_set_stroke_color(ctx, prv_accent());
    graphics_context_set_stroke_width(ctx, big ? 3 : 2);
    graphics_draw_line(ctx, mid, tip);
  }

  graphics_context_set_fill_color(ctx, GREY_LINE);
  graphics_fill_circle(ctx, c, big ? 6 : 4);
  graphics_context_set_fill_color(ctx, GColorBlack);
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
  if (!s_active && (changed & HOUR_UNIT)) {
    prv_update_health();  // cheap safety refresh in case events were missed
  }
  layer_mark_dirty(s_canvas);
}

static bool prv_active_allowed(void) {
  if (s_settings.active_mode == ACTIVE_NEVER) { return false; }
  if (s_settings.low_battery_passive && !s_battery.is_charging &&
      s_battery.charge_percent <= 20) {
    return false;
  }
  return true;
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
  if ((t = dict_find(iter, MESSAGE_KEY_AccentColor))) {
    s_settings.accent_argb = GColorFromHEX(prv_tuple_int(t)).argb;
  }
  prv_save_settings();
  prv_subscribe_health();
  prv_apply_mode();
  layer_mark_dirty(s_canvas);
}

// ---------------------------------------------------------------- lifecycle

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect b = layer_get_bounds(root);
  prv_build_paths(prv_dial_radius(b));
  s_canvas = layer_create(b);
  layer_set_update_proc(s_canvas, prv_canvas_update);
  layer_add_child(root, s_canvas);
}

static void prv_window_unload(Window *window) {
  layer_destroy(s_canvas);
  gpath_destroy(s_hour_path);
  gpath_destroy(s_minute_path);
  gpath_destroy(s_triangle_path);
  s_hour_path = s_minute_path = s_triangle_path = NULL;
}

static void prv_init(void) {
  prv_load_settings();
  s_battery = battery_state_service_peek();

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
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
  prv_subscribe_health();
  prv_apply_mode();

  app_message_register_inbox_received(prv_inbox_received);
  app_message_open(256, 64);
}

static void prv_deinit(void) {
  tick_timer_service_unsubscribe();
  accel_tap_service_unsubscribe();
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
