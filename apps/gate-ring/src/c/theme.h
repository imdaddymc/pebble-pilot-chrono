// Light, dark and auto colours. Define DEFAULT_THEME_MODE before including this,
// and pick colours with s_dark. The same file is in each app.
#pragma once
#include <pebble.h>

enum { THEME_LIGHT = 0, THEME_DARK = 1, THEME_AUTO = 2 };   // auto: dark between two hours of the day

#define PERSIST_THEME 100

static struct { uint8_t mode, dark_from, light_from; } s_theme;
static bool s_dark;

static bool theme_want_dark(void) {
  if (s_theme.mode != THEME_AUTO) { return s_theme.mode == THEME_DARK; }
  time_t now = time(NULL);
  int h = localtime(&now)->tm_hour, from = s_theme.dark_from, to = s_theme.light_from;
  // The dark hours usually run past midnight. Equal hours mean never dark.
  return from <= to ? (h >= from && h < to) : (h >= from || h < to);
}

// Call before any window is made.
static void theme_load(void) {
  s_theme.mode = DEFAULT_THEME_MODE;
  s_theme.dark_from = 19;
  s_theme.light_from = 7;
  uint8_t v[3];
  if (persist_read_data(PERSIST_THEME, v, sizeof(v)) == (int)sizeof(v) && v[0] <= THEME_AUTO && v[1] < 24 && v[2] < 24) {
    s_theme.mode = v[0];
    s_theme.dark_from = v[1];
    s_theme.light_from = v[2];
  }
  s_dark = theme_want_dark();
}

// Call every minute: redraws the screen on show when Auto changes over.
static void theme_tick(void) {
  bool dark = theme_want_dark();
  if (dark == s_dark) { return; }
  s_dark = dark;
  Window *top = window_stack_get_top_window();
  if (top) { layer_mark_dirty(window_get_root_layer(top)); }
}

static void theme_setting(DictionaryIterator *it, uint32_t key, int max, uint8_t *out, bool *changed) {
  Tuple *t = dict_find(it, key);
  if (!t) { return; }
  // The settings page sends text ("19"); our own phone code sends numbers.
  int v = t->type == TUPLE_CSTRING ? atoi(t->value->cstring) : t->length == 1 ? t->value->uint8 : (int)t->value->int32;
  if (v >= 0 && v <= max) { *out = v; *changed = true; }
}

// Call first for every message from the phone.
static void theme_received(DictionaryIterator *it) {
  bool changed = false;
  theme_setting(it, MESSAGE_KEY_ThemeMode, THEME_AUTO, &s_theme.mode, &changed);
  theme_setting(it, MESSAGE_KEY_DarkFrom, 23, &s_theme.dark_from, &changed);
  theme_setting(it, MESSAGE_KEY_LightFrom, 23, &s_theme.light_from, &changed);
  if (!changed) { return; }
  uint8_t v[3] = { s_theme.mode, s_theme.dark_from, s_theme.light_from };
  persist_write_data(PERSIST_THEME, v, sizeof(v));
  theme_tick();
}
