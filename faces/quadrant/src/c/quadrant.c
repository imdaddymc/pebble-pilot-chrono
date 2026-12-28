// Quadrant: an original hybrid watch face for Pebble Round 2.
// A clean white dial split into four quadrants by a fine X. Weather sits at
// the top, the date on the left, a digital hour/minute readout on the right,
// and the notification count with battery at the bottom, under black stick
// hands and an accent seconds hand. No brand names or logos are drawn.
//
// Battery strategy:
//  * Passive mode (default): redraws once a minute, no seconds.
//  * Active mode: a wrist flick switches to once-a-second updates with the
//    seconds hand and seconds digits for a set time, then back to passive.
//  * Optionally stays passive at 20% battery or lower.
#include <pebble.h>
#include "look_light.h"

#define SETTINGS_KEY 1
#define ALERTS_KEY 2
#define WEATHER_KEY 3
#define THEME_KEY 4
#define SETTINGS_VERSION 1
#define WEATHER_STALE_S (3 * 60 * 60)
#define WEATHER_REFRESH_S (30 * 60)

typedef enum {
  ACTIVE_ON_FLICK = 0,
  ACTIVE_ALWAYS = 1,
  ACTIVE_NEVER = 2,
} ActiveMode;

typedef enum {
  ICON_CLEAR_DAY = 0,
  ICON_CLEAR_NIGHT = 1,
  ICON_PARTLY = 2,
  ICON_CLOUDY = 3,
  ICON_FOG = 4,
  ICON_RAIN = 5,
  ICON_SNOW = 6,
  ICON_STORM = 7,
  ICON_COUNT
} WeatherIcon;

typedef struct {
  uint8_t version;
  uint8_t active_mode;
  uint8_t active_seconds;
  bool low_battery_passive;
  bool show_weather;
  bool show_digital;
  uint8_t accent_argb;
} Settings;

typedef struct {
  int16_t temp;
  uint8_t icon;
  time_t at;
} Weather;

typedef enum {
  THEME_LIGHT = 0,
  THEME_DARK = 1,
  THEME_AUTO = 2,  // dark between two hours of the day
} ThemeMode;

// CI builds a preview with Auto as the default to photograph both modes.
#ifndef DEFAULT_THEME_MODE
#define DEFAULT_THEME_MODE THEME_LIGHT
#endif

typedef struct {
  uint8_t mode;
  uint8_t dark_from;
  uint8_t light_from;
} Theme;

static Settings s_settings;
static Theme s_theme;
static bool s_dark;
static Weather s_weather;
static time_t s_weather_asked_at;

static Window *s_window;
static Layer *s_canvas;
static AppTimer *s_active_timer;
static bool s_active;

static GBitmap *s_dial;
static GFont s_font_big;
static GFont s_font_mid;
static GFont s_font_small;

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
    .active_mode = ACTIVE_ON_FLICK,
    .active_seconds = 15,
    .low_battery_passive = true,
    .show_weather = true,
    .show_digital = true,
    .accent_argb = GColorOrangeARGB8,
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
  if (s_settings.active_mode > ACTIVE_NEVER) { s_settings.active_mode = ACTIVE_ON_FLICK; }
}

static void prv_save_settings(void) {
  persist_write_data(SETTINGS_KEY, &s_settings, sizeof(s_settings));
}

// The drawing colours for the current mode. Greys swap so they keep their weight.
static GColor prv_bg(void) { return s_dark ? GColorBlack : GColorWhite; }
static GColor prv_ink(void) { return s_dark ? GColorWhite : GColorBlack; }
static GColor prv_ink_soft(void) { return s_dark ? GColorLightGray : GColorDarkGray; }
static GColor prv_ink_faint(void) { return s_dark ? GColorDarkGray : GColorLightGray; }

static GColor prv_accent(void) {
  // An accent the same as the background would vanish, so draw it in ink.
  GColor accent = (GColor) { .argb = s_settings.accent_argb };
  return gcolor_equal(accent, prv_bg()) ? prv_ink() : accent;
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
  s_dial = gbitmap_create_with_resource(dark ? RESOURCE_ID_DIAL_DARK : RESOURCE_ID_DIAL);
  window_set_background_color(s_window, prv_bg());
  layer_mark_dirty(s_canvas);
}

static bool prv_theme_received(DictionaryIterator *iter) {
  bool changed = false;
  Tuple *t;
  if ((t = dict_find(iter, MESSAGE_KEY_ThemeMode))) {
    int32_t v = prv_tuple_int(t);
    s_theme.mode = (v >= 0 && v <= THEME_AUTO) ? (uint8_t)v : THEME_LIGHT;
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

// ---------------------------------------------------------------- weather

static bool prv_weather_fresh(void) {
  return s_weather.at > 0 && time(NULL) - s_weather.at < WEATHER_STALE_S;
}

static void prv_request_weather(void) {
  if (!s_settings.show_weather || !connection_service_peek_pebble_app_connection()) { return; }
  DictionaryIterator *out;
  if (app_message_outbox_begin(&out) != APP_MSG_OK) { return; }
  dict_write_uint8(out, MESSAGE_KEY_WeatherReq, 1);
  if (app_message_outbox_send() == APP_MSG_OK) {
    s_weather_asked_at = time(NULL);
  }
}

static void prv_maybe_refresh_weather(void) {
  time_t now = time(NULL);
  if (now - s_weather.at >= WEATHER_REFRESH_S && now - s_weather_asked_at >= WEATHER_REFRESH_S / 2) {
    prv_request_weather();
  }
}

// ---------------------------------------------------------------- drawing

// Draw text centred on p. Barlow's digits and capitals sit about 0.62 of the
// font size below the top of the text box.
static void prv_text(GContext *ctx, const char *txt, GFont f, GPoint p, int16_t size, GColor col) {
  graphics_context_set_text_color(ctx, col);
  graphics_draw_text(ctx, txt, f, GRect(p.x - 60, p.y - size * 62 / 100, 120, size + 8),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

static int16_t prv_text_width(const char *txt, GFont f) {
  return graphics_text_layout_get_content_size(txt, f, GRect(0, 0, 200, 60),
                                               GTextOverflowModeFill, GTextAlignmentLeft).w;
}

static void prv_cloud(GContext *ctx, GPoint c, GColor col) {
  graphics_context_set_fill_color(ctx, col);
  graphics_fill_circle(ctx, GPoint(c.x - 5, c.y + 1), 5);
  graphics_fill_circle(ctx, GPoint(c.x + 2, c.y - 2), 7);
  graphics_fill_circle(ctx, GPoint(c.x + 8, c.y + 2), 4);
  graphics_fill_rect(ctx, GRect(c.x - 5, c.y + 1, 13, 5), 0, GCornerNone);
}

static void prv_sun(GContext *ctx, GPoint c, int16_t r, GColor col) {
  graphics_context_set_fill_color(ctx, col);
  graphics_fill_circle(ctx, c, r);
  graphics_context_set_stroke_color(ctx, col);
  graphics_context_set_stroke_width(ctx, 2);
  for (int i = 0; i < 8; i++) {
    int32_t a = TRIG_MAX_ANGLE * i / 8;
    GPoint p1 = GPoint(c.x + sin_lookup(a) * (r + 3) / TRIG_MAX_RATIO,
                       c.y - cos_lookup(a) * (r + 3) / TRIG_MAX_RATIO);
    GPoint p2 = GPoint(c.x + sin_lookup(a) * (r + 6) / TRIG_MAX_RATIO,
                       c.y - cos_lookup(a) * (r + 6) / TRIG_MAX_RATIO);
    graphics_draw_line(ctx, p1, p2);
  }
}

static void prv_draw_weather_icon(GContext *ctx, GPoint c, uint8_t icon) {
  GColor ink = prv_ink_soft();
  graphics_context_set_stroke_width(ctx, 2);
  switch (icon) {
    case ICON_CLEAR_DAY:
      prv_sun(ctx, c, 5, prv_accent());
      break;
    case ICON_CLEAR_NIGHT:
      graphics_context_set_fill_color(ctx, ink);
      graphics_fill_circle(ctx, c, 8);
      graphics_context_set_fill_color(ctx, prv_bg());
      graphics_fill_circle(ctx, GPoint(c.x + 5, c.y - 4), 7);
      break;
    case ICON_PARTLY:
      prv_sun(ctx, GPoint(c.x - 4, c.y - 3), 4, prv_accent());
      prv_cloud(ctx, GPoint(c.x + 2, c.y + 3), ink);
      break;
    case ICON_FOG:
      graphics_context_set_stroke_color(ctx, ink);
      for (int i = -1; i <= 1; i++) {
        int16_t dx = i == 0 ? 3 : 0;
        graphics_draw_line(ctx, GPoint(c.x - 9 + dx, c.y + i * 5), GPoint(c.x + 9 + dx, c.y + i * 5));
      }
      break;
    case ICON_RAIN:
    case ICON_SNOW:
    case ICON_STORM: {
      GPoint cc = GPoint(c.x, c.y - 3);
      prv_cloud(ctx, cc, ink);
      if (icon == ICON_RAIN) {
        graphics_context_set_stroke_color(ctx, ink);
        for (int i = -1; i <= 1; i++) {
          graphics_draw_line(ctx, GPoint(cc.x + i * 6 + 1, cc.y + 9), GPoint(cc.x + i * 6 - 1, cc.y + 13));
        }
      } else if (icon == ICON_SNOW) {
        graphics_context_set_fill_color(ctx, ink);
        for (int i = -1; i <= 1; i++) {
          graphics_fill_circle(ctx, GPoint(cc.x + i * 6, cc.y + 11 + (i == 0 ? 1 : 0)), 1);
        }
      } else {
        graphics_context_set_stroke_color(ctx, prv_accent());
        graphics_draw_line(ctx, GPoint(cc.x + 2, cc.y + 7), GPoint(cc.x - 1, cc.y + 11));
        graphics_draw_line(ctx, GPoint(cc.x - 1, cc.y + 11), GPoint(cc.x + 2, cc.y + 11));
        graphics_draw_line(ctx, GPoint(cc.x + 2, cc.y + 11), GPoint(cc.x - 1, cc.y + 15));
      }
      break;
    }
    case ICON_CLOUDY:
    default:
      prv_cloud(ctx, c, ink);
      break;
  }
}

static void prv_draw_top(GContext *ctx, GPoint c, struct tm *t) {
  GPoint tp = GPoint(c.x, c.y - 84);
  if (!s_settings.show_weather) {
    char month[8];
    strftime(month, sizeof(month), "%b", t);
    for (char *p = month; *p; p++) { if (*p >= 'a' && *p <= 'z') { *p -= 32; } }
    prv_text(ctx, month, s_font_mid, tp, 34, prv_ink());
    return;
  }
  char temp[8] = "--";
  if (prv_weather_fresh()) {
    snprintf(temp, sizeof(temp), "%d", s_weather.temp);
  }
  // Shift the number left a touch so number + degree ring read as centred.
  prv_text(ctx, temp, s_font_mid, GPoint(tp.x - 3, tp.y), 34, prv_ink());
  int16_t w = prv_text_width(temp, s_font_mid);
  graphics_context_set_stroke_color(ctx, prv_ink());
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_circle(ctx, GPoint(tp.x - 3 + w / 2 + 6, tp.y - 9), 3);
  if (prv_weather_fresh()) {
    prv_draw_weather_icon(ctx, GPoint(c.x, c.y - 50), s_weather.icon);
  }
}

static void prv_draw_left(GContext *ctx, GPoint c, struct tm *t) {
  char day[4], wday[8];
  strftime(day, sizeof(day), "%d", t);
  strftime(wday, sizeof(wday), "%a", t);
  for (char *p = wday; *p; p++) { if (*p >= 'a' && *p <= 'z') { *p -= 32; } }
  prv_text(ctx, day, s_font_big, GPoint(c.x - 66, c.y - 14), 40, prv_ink());
  prv_text(ctx, wday, s_font_small, GPoint(c.x - 66, c.y + 20), 20, prv_ink_soft());
}

static void prv_draw_right(GContext *ctx, GPoint c, struct tm *t) {
  if (!s_settings.show_digital) { return; }
  char hh[4], mm[4];
  if (clock_is_24h_style()) {
    strftime(hh, sizeof(hh), "%H", t);
  } else {
    int h = t->tm_hour % 12;
    snprintf(hh, sizeof(hh), "%d", h ? h : 12);
  }
  strftime(mm, sizeof(mm), "%M", t);
  prv_text(ctx, hh, s_font_big, GPoint(c.x + 66, c.y - 14), 40, prv_ink());
  prv_text(ctx, mm, s_font_big, GPoint(c.x + 66, c.y + 20), 40, prv_accent());
  if (s_active) {
    char ss[4];
    snprintf(ss, sizeof(ss), "%02d", t->tm_sec);
    prv_text(ctx, ss, s_font_small, GPoint(c.x + 104, c.y - 18), 20, prv_ink_soft());
  }
}

static void prv_draw_bottom(GContext *ctx, GPoint c) {
  if (!connection_service_peek_pebble_app_connection()) {
    prv_text(ctx, "NO PHONE", s_font_small, GPoint(c.x, c.y + 66), 20, prv_ink_soft());
  } else {
    char n[12];
    if (s_alerts > 9) {
      snprintf(n, sizeof(n), "9+");
    } else {
      snprintf(n, sizeof(n), "%d", (int)s_alerts);
    }
    prv_text(ctx, n, s_font_mid, GPoint(c.x, c.y + 66), 34,
             s_alerts ? prv_accent() : prv_ink_faint());
  }
  char batt[16];
  if (s_battery.is_charging) {
    snprintf(batt, sizeof(batt), "CHG %d%%", s_battery.charge_percent);
  } else {
    snprintf(batt, sizeof(batt), "%d%%", s_battery.charge_percent);
  }
  prv_text(ctx, batt, s_font_small, GPoint(c.x, c.y + 98), 20,
           (!s_battery.is_charging && s_battery.charge_percent <= 20) ? prv_accent()
                                                                       : prv_ink_soft());
}

static GPoint prv_polar(GPoint c, int32_t angle, int32_t r) {
  return GPoint(c.x + (int16_t)(sin_lookup(angle) * r / TRIG_MAX_RATIO),
                c.y - (int16_t)(cos_lookup(angle) * r / TRIG_MAX_RATIO));
}

static void prv_stick(GContext *ctx, GPoint c, int32_t a, int16_t len, int16_t tail, int16_t w) {
  GPoint p = prv_polar(c, a + TRIG_MAX_ANGLE / 2, tail);
  GPoint q = prv_polar(c, a, len);
  // A background-coloured halo keeps the hands readable over the numbers.
  graphics_context_set_stroke_color(ctx, prv_bg());
  graphics_context_set_stroke_width(ctx, w + 3);
  graphics_draw_line(ctx, p, q);
  graphics_context_set_stroke_color(ctx, prv_ink());
  graphics_context_set_stroke_width(ctx, w);
  graphics_draw_line(ctx, p, q);
}

static void prv_canvas_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  GPoint c = grect_center_point(&b);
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

  // Accent marker at 12.
  GPoint tri[3] = { GPoint(c.x - 6, 8), GPoint(c.x + 6, 8), GPoint(c.x, 17) };
  GPathInfo tri_info = { .num_points = 3, .points = tri };
  GPath *tri_path = gpath_create(&tri_info);
  graphics_context_set_fill_color(ctx, prv_accent());
  gpath_draw_filled(ctx, tri_path);
  gpath_destroy(tri_path);

  prv_draw_top(ctx, c, t);
  prv_draw_left(ctx, c, t);
  prv_draw_right(ctx, c, t);
  prv_draw_bottom(ctx, c);

  int32_t min_angle = TRIG_MAX_ANGLE * (t->tm_min * 60 + (s_active ? t->tm_sec : 0)) / 3600;
  int32_t hour_angle = TRIG_MAX_ANGLE * ((t->tm_hour % 12) * 60 + t->tm_min) / 720;
  prv_stick(ctx, c, hour_angle, 62, 14, 9);
  prv_stick(ctx, c, min_angle, 100, 14, 7);

  if (s_active) {
    int32_t sa = TRIG_MAX_ANGLE * t->tm_sec / 60;
    graphics_context_set_stroke_color(ctx, prv_accent());
    graphics_context_set_stroke_width(ctx, 2);
    graphics_draw_line(ctx, prv_polar(c, sa + TRIG_MAX_ANGLE / 2, 24), prv_polar(c, sa, 118));
  }
  graphics_context_set_fill_color(ctx, prv_accent());
  graphics_fill_circle(ctx, c, 7);
  graphics_context_set_fill_color(ctx, prv_bg());
  graphics_fill_circle(ctx, c, 2);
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
  if (connected) { prv_maybe_refresh_weather(); }
  layer_mark_dirty(s_canvas);
}

// ---------------------------------------------------------------- modes

static void prv_tick_handler(struct tm *tick_time, TimeUnits changed) {
  prv_apply_theme();  // every tick, so a clock or time zone change is noticed too
  if (changed & MINUTE_UNIT) { look_light_minute(); }
  if (changed & MINUTE_UNIT) { prv_maybe_refresh_weather(); }
  layer_mark_dirty(s_canvas);
}

static bool prv_low_battery(void) {
  return s_settings.low_battery_passive && !s_battery.is_charging &&
         s_battery.charge_percent <= 20;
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

static void prv_battery_handler(BatteryChargeState state) {
  bool was_allowed = prv_active_allowed();
  s_battery = state;
  look_light_set_low_battery(prv_low_battery());
  // Crossing the low-battery threshold (or plugging in / unplugging) re-applies
  // the mode, so "Always active" drops to passive at 20% and resumes on charge.
  if (prv_active_allowed() != was_allowed) {
    prv_apply_mode();
  }
  // The battery readout is cached; the next tick redraws it.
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
  prv_set_active(true);
  uint32_t ms = (uint32_t)(s_settings.active_seconds ? s_settings.active_seconds : 15) * 1000;
  if (s_active_timer && app_timer_reschedule(s_active_timer, ms)) { return; }
  s_active_timer = app_timer_register(ms, prv_active_timeout, NULL);
}

// ---------------------------------------------------------------- inbox

static void prv_inbox_received(DictionaryIterator *iter, void *context) {
  Tuple *t;
  bool weather = false;
  if ((t = dict_find(iter, MESSAGE_KEY_Temperature))) {
    s_weather.temp = (int16_t)prv_tuple_int(t);
    weather = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_WeatherIcon))) {
    int32_t v = prv_tuple_int(t);
    s_weather.icon = (v >= 0 && v < ICON_COUNT) ? (uint8_t)v : ICON_CLOUDY;
  }
  if (weather) {
    s_weather.at = time(NULL);
    persist_write_data(WEATHER_KEY, &s_weather, sizeof(s_weather));
    layer_mark_dirty(s_canvas);
    return;
  }

  bool settings = prv_theme_received(iter);
  if ((t = dict_find(iter, MESSAGE_KEY_ActiveMode))) {
    int32_t v = prv_tuple_int(t);
    s_settings.active_mode = (v >= 0 && v <= ACTIVE_NEVER) ? (uint8_t)v : ACTIVE_ON_FLICK;
    settings = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_ActiveSeconds))) {
    int32_t v = prv_tuple_int(t);
    s_settings.active_seconds = (uint8_t)(v < 5 ? 5 : (v > 60 ? 60 : v));
    settings = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_LowBatteryPassive))) {
    s_settings.low_battery_passive = prv_tuple_int(t) != 0;
    settings = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_LookToLight))) {
    look_light_set_enabled(prv_tuple_int(t) != 0);
  }
  if ((t = dict_find(iter, MESSAGE_KEY_ShowWeather))) {
    s_settings.show_weather = prv_tuple_int(t) != 0;
    settings = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_ShowDigital))) {
    s_settings.show_digital = prv_tuple_int(t) != 0;
    settings = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_AccentColor))) {
    s_settings.accent_argb = GColorFromHEX(prv_tuple_int(t)).argb;
    settings = true;
  }
  if (settings) {
    prv_save_settings();
    look_light_set_low_battery(prv_low_battery());
    prv_apply_mode();
    layer_mark_dirty(s_canvas);
  }
}

// ---------------------------------------------------------------- lifecycle

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect b = layer_get_bounds(root);
  s_font_big = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_BARLOW_40));
  s_font_mid = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_BARLOW_34));
  s_font_small = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_BARLOW_20));
  s_canvas = layer_create(b);
  layer_set_update_proc(s_canvas, prv_canvas_update);
  layer_add_child(root, s_canvas);
  prv_apply_theme();
}

static void prv_window_unload(Window *window) {
  layer_destroy(s_canvas);
  if (s_dial) { gbitmap_destroy(s_dial); s_dial = NULL; }
  fonts_unload_custom_font(s_font_big);
  fonts_unload_custom_font(s_font_mid);
  fonts_unload_custom_font(s_font_small);
}

static void prv_init(void) {
  prv_load_settings();
  prv_load_theme();
  s_battery = battery_state_service_peek();
  if (persist_exists(WEATHER_KEY) &&
      persist_read_data(WEATHER_KEY, &s_weather, sizeof(s_weather)) != (int)sizeof(s_weather)) {
    s_weather = (Weather) { 0 };
  }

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
  prv_apply_mode();

  app_message_register_inbox_received(prv_inbox_received);
  app_message_open(256, 64);
  // The phone side also fetches weather when it starts; this covers the case
  // where it was already running.
  prv_maybe_refresh_weather();
}

static void prv_deinit(void) {
  tick_timer_service_unsubscribe();
  accel_tap_service_unsubscribe();
  look_light_deinit();
  battery_state_service_unsubscribe();
  app_focus_service_unsubscribe();
  connection_service_unsubscribe();
  window_destroy(s_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
