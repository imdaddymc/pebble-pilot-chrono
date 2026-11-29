// Round Caddie: golf GPS for Pebble Round 2.
// The phone does GPS and course data; the watch shows distances and sends button presses.

#include <pebble.h>

enum { CMD_HELLO, CMD_FIND, CMD_SELECT, CMD_HOLE, CMD_MARK, CMD_ADD, CMD_UNDO, CMD_SCORECARD, CMD_END };
enum { TYPE_STATUS = 1, TYPE_ITEM, TYPE_HOLE, TYPE_CARD };

#define MAX_ITEMS 16
#define MAX_HOLES 36

typedef struct { char title[41]; char sub[32]; } Item;
typedef struct { int ref, par, strokes; } CardRow;

static Item s_items[MAX_ITEMS];
static int s_item_count;
static char s_status[96] = "Starting...";

static struct {
  bool have;
  int hole, hole_count, par, front, center, back, accuracy, strokes, shot, from_mark, units;
  char course[41];
} s_hole;

static CardRow s_card[MAX_HOLES];
static int s_card_count, s_card_current;

static Window *s_menu_win, *s_hole_win, *s_card_win;
static MenuLayer *s_menu, *s_card_menu;
static TextLayer *s_menu_status;
static Layer *s_canvas;
static GFont s_font_big, s_font_med;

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
    r->strokes = atoi(s); while (*s && *s != ',') { s++; } if (*s) { s++; }
  }
}

static void refresh_menu(void) {
  if (!s_menu) { return; }
  layer_set_hidden(menu_layer_get_layer(s_menu), s_item_count == 0);
  layer_set_hidden(text_layer_get_layer(s_menu_status), s_item_count > 0);
  text_layer_set_text(s_menu_status, s_status);
  menu_layer_reload_data(s_menu);
}

static void inbox_received(DictionaryIterator *it, void *ctx) {
#ifdef DEMO
  return;  // sample data only; the emulator's phone side would overwrite it
#endif
  int type = get_int(it, MESSAGE_KEY_Type, 0);
  if (type == TYPE_STATUS) {
    get_str(it, MESSAGE_KEY_Text, s_status, sizeof(s_status));
    s_hole.have = false;
    refresh_menu();
    if (s_canvas) { layer_mark_dirty(s_canvas); }
  } else if (type == TYPE_ITEM) {
    int i = get_int(it, MESSAGE_KEY_Index, 0);
    int n = get_int(it, MESSAGE_KEY_Count, 0);
    if (i == 0) { s_item_count = 0; }
    if (i < MAX_ITEMS && i == s_item_count) {
      get_str(it, MESSAGE_KEY_Text, s_items[i].title, sizeof(s_items[i].title));
      s_items[i].sub[0] = 0;
      get_str(it, MESSAGE_KEY_Sub, s_items[i].sub, sizeof(s_items[i].sub));
      s_item_count = i + 1;
    }
    (void)n;
    refresh_menu();
  } else if (type == TYPE_HOLE) {
    int prev_hole = s_hole.hole;
    s_hole.have = true;
    s_hole.hole = get_int(it, MESSAGE_KEY_Hole, 0);
    s_hole.hole_count = get_int(it, MESSAGE_KEY_HoleCount, 0);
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
    if (s_canvas) { layer_mark_dirty(s_canvas); }
  } else if (type == TYPE_CARD) {
    char buf[256] = "";
    get_str(it, MESSAGE_KEY_Text, buf, sizeof(buf));
    parse_card(buf);
    s_card_current = get_int(it, MESSAGE_KEY_Hole, 0);
    if (s_card_menu) { menu_layer_reload_data(s_card_menu); }
  }
}

// ---------------------------------------------------------------- hole screen

static void fmt_dist(char *buf, size_t n, int v) {
  if (v < 0) { snprintf(buf, n, "--"); } else { snprintf(buf, n, "%d", v); }
}

static void draw_text(GContext *ctx, const char *t, GFont f, int y, int h, GColor c) {
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, t, f, GRect(0, y, 260, h), GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentCenter, NULL);
}

static void canvas_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, b, 0, GCornerNone);

  // Outer ring shows GPS quality: green good, amber fair, red poor, grey none.
  GColor ring = GColorLightGray;
  if (s_hole.have && s_hole.accuracy >= 0) {
    ring = s_hole.accuracy <= 8 ? GColorIslamicGreen
         : s_hole.accuracy <= 20 ? GColorChromeYellow : GColorRed;
  }
  graphics_context_set_fill_color(ctx, ring);
  graphics_fill_radial(ctx, b, GOvalScaleModeFitCircle, 7, 0, TRIG_MAX_ANGLE);

  GFont g14 = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  GFont g18b = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  GFont g24b = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);

  if (!s_hole.have) {
    draw_text(ctx, s_status, g24b, 90, 90, GColorBlack);
    return;
  }

  char buf[48], num[12];
  const char *u = s_hole.units ? "M" : "YD";

  if (s_hole.hole > 0) {
    snprintf(buf, sizeof(buf), "HOLE %d", s_hole.hole);
    draw_text(ctx, buf, g24b, 22, 28, GColorBlack);
    if (s_hole.par > 0) { snprintf(buf, sizeof(buf), "PAR %d", s_hole.par); }
    else { snprintf(buf, sizeof(buf), "%s", s_hole.course); }
    draw_text(ctx, buf, g18b, 48, 22, GColorIslamicGreen);
  } else {
    draw_text(ctx, "NEAREST GREEN", g18b, 30, 22, GColorBlack);
    draw_text(ctx, s_hole.course, g14, 50, 18, GColorDarkGray);
  }

  // Back above, centre big in the middle, front below, the way rangefinders read.
  fmt_dist(num, sizeof(num), s_hole.back);
  snprintf(buf, sizeof(buf), "BACK  %s", num);
  draw_text(ctx, buf, s_font_med, 72, 30, GColorDarkGray);

  fmt_dist(num, sizeof(num), s_hole.center);
  draw_text(ctx, num, s_font_big, 96, 80, GColorBlack);
  GSize sz = graphics_text_layout_get_content_size(num, s_font_big, GRect(0, 0, 260, 80),
                                                   GTextOverflowModeWordWrap, GTextAlignmentLeft);
  graphics_context_set_text_color(ctx, GColorDarkGray);
  graphics_draw_text(ctx, u, g18b, GRect(130 + sz.w / 2 + 3, 146, 40, 22),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);

  fmt_dist(num, sizeof(num), s_hole.front);
  snprintf(buf, sizeof(buf), "FRONT  %s", num);
  draw_text(ctx, buf, s_font_med, 172, 30, GColorDarkGray);

  // Shots: stroke count and the last measured shot.
  graphics_context_set_stroke_color(ctx, GColorLightGray);
  graphics_draw_line(ctx, GPoint(70, 206), GPoint(190, 206));
  if (s_hole.shot >= 0) {
    snprintf(buf, sizeof(buf), "STROKES %d  ·  LAST %d", s_hole.strokes, s_hole.shot);
  } else if (s_hole.from_mark >= 0) {
    snprintf(buf, sizeof(buf), "STROKES %d  ·  %d SO FAR", s_hole.strokes, s_hole.from_mark);
  } else {
    snprintf(buf, sizeof(buf), "STROKES %d", s_hole.strokes);
  }
  draw_text(ctx, buf, g18b, 208, 22, GColorBlack);
}

static void hole_up(ClickRecognizerRef r, void *c) { send_cmd(CMD_HOLE, -1); }
static void hole_down(ClickRecognizerRef r, void *c) { send_cmd(CMD_HOLE, 1); }
static void mark_shot(ClickRecognizerRef r, void *c) {
  vibes_short_pulse();
  send_cmd(CMD_MARK, 0);
}
static void add_stroke(ClickRecognizerRef r, void *c) {
  static const uint32_t seg[] = { 60, 80, 60 };
  vibes_enqueue_custom_pattern((VibePattern){ .durations = seg, .num_segments = 3 });
  send_cmd(CMD_ADD, 0);
}
static void undo_stroke(ClickRecognizerRef r, void *c) {
  vibes_long_pulse();
  send_cmd(CMD_UNDO, 0);
}
static void open_card(ClickRecognizerRef r, void *c) {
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
}

static void hole_unload(Window *w) {
  layer_destroy(s_canvas);
  s_canvas = NULL;
}

// ---------------------------------------------------------------- scorecard

static int card_totals(int *par) {
  int strokes = 0; *par = 0;
  for (int i = 0; i < s_card_count; i++) {
    if (s_card[i].strokes > 0) { strokes += s_card[i].strokes; *par += s_card[i].par; }
  }
  return strokes;
}

static uint16_t card_rows(MenuLayer *m, uint16_t sec, void *c) { return s_card_count + 2; }

static void card_draw(GContext *ctx, const Layer *cell, MenuIndex *idx, void *c) {
  char t[32], s[40];
  int n = idx->row;
  if (n == 0) {
    int par, total = card_totals(&par);
    int diff = total - par;
    snprintf(t, sizeof(t), "Total %d", total);
    if (total == 0) { snprintf(s, sizeof(s), "No strokes yet"); }
    else if (diff == 0) { snprintf(s, sizeof(s), "Even par"); }
    else { snprintf(s, sizeof(s), "%+d to par", diff); }
  } else if (n <= s_card_count) {
    CardRow *r = &s_card[n - 1];
    if (r->ref > 0) { snprintf(t, sizeof(t), r->par ? "Hole %d  ·  par %d" : "Hole %d", r->ref, r->par); }
    else { snprintf(t, sizeof(t), "Strokes"); }
    if (r->strokes == 0) { snprintf(s, sizeof(s), "-"); }
    else if (r->par) { snprintf(s, sizeof(s), "%d  (%+d)", r->strokes, r->strokes - r->par); }
    else { snprintf(s, sizeof(s), "%d", r->strokes); }
  } else {
    snprintf(t, sizeof(t), "End round");
    snprintf(s, sizeof(s), "Hold to finish");
  }
  if (menu_cell_layer_is_highlighted(cell)) {
    menu_cell_basic_draw(ctx, cell, t, s, NULL);
  } else {
    // Round menus hide subtitles on unselected rows, so put both on one line.
    char line[72];
    snprintf(line, sizeof(line), "%s  ·  %s", t, s);
    GRect b = layer_get_bounds(cell);
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, line, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                       GRect(0, b.size.h / 2 - 13, b.size.w, 24), GTextOverflowModeTrailingEllipsis,
                       GTextAlignmentCenter, NULL);
  }
}

static void card_long_select(MenuLayer *m, MenuIndex *idx, void *c) {
  if (idx->row == s_card_count + 1) {
    send_cmd(CMD_END, 0);
    vibes_short_pulse();
    window_stack_remove(s_card_win, false);
    window_stack_remove(s_hole_win, true);
    send_cmd(CMD_HELLO, 0);
  }
}

static void card_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_card_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_center_focused(s_card_menu, true);
  menu_layer_set_highlight_colors(s_card_menu, GColorIslamicGreen, GColorWhite);
  menu_layer_set_callbacks(s_card_menu, NULL, (MenuLayerCallbacks){
    .get_num_rows = card_rows, .draw_row = card_draw, .select_long_click = card_long_select });
  menu_layer_set_click_config_onto_window(s_card_menu, w);
  layer_add_child(root, menu_layer_get_layer(s_card_menu));
}

static void card_unload(Window *w) {
  menu_layer_destroy(s_card_menu);
  s_card_menu = NULL;
}

// ---------------------------------------------------------------- course menu

static uint16_t menu_rows(MenuLayer *m, uint16_t sec, void *c) { return s_item_count; }

static void menu_draw(GContext *ctx, const Layer *cell, MenuIndex *idx, void *c) {
  Item *it = &s_items[idx->row];
  menu_cell_basic_draw(ctx, cell, it->title, it->sub[0] ? it->sub : NULL, NULL);
}

static void menu_select(MenuLayer *m, MenuIndex *idx, void *c) {
  s_hole.have = false;
  snprintf(s_status, sizeof(s_status), "Loading course...");
  send_cmd(CMD_SELECT, idx->row);
  window_stack_push(s_hole_win, true);
}

static void menu_long_select(MenuLayer *m, MenuIndex *idx, void *c) {
  s_item_count = 0;
  snprintf(s_status, sizeof(s_status), "Finding golf courses...");
  refresh_menu();
  send_cmd(CMD_FIND, 0);
}

static void menu_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  GRect b = layer_get_bounds(root);
  s_menu = menu_layer_create(b);
  menu_layer_set_center_focused(s_menu, true);
  menu_layer_set_highlight_colors(s_menu, GColorIslamicGreen, GColorWhite);
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks){
    .get_num_rows = menu_rows, .draw_row = menu_draw,
    .select_click = menu_select, .select_long_click = menu_long_select });
  menu_layer_set_click_config_onto_window(s_menu, w);
  layer_add_child(root, menu_layer_get_layer(s_menu));

  s_menu_status = text_layer_create(GRect(30, 90, b.size.w - 60, 90));
  text_layer_set_font(s_menu_status, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD));
  text_layer_set_text_alignment(s_menu_status, GTextAlignmentCenter);
  layer_add_child(root, text_layer_get_layer(s_menu_status));
  refresh_menu();
}

static void menu_unload(Window *w) {
  menu_layer_destroy(s_menu);
  text_layer_destroy(s_menu_status);
  s_menu = NULL;
}

// ---------------------------------------------------------------- demo data for screenshots

#ifdef DEMO
static int s_demo_step;
static void demo_tap(AccelAxisType axis, int32_t dir) {
  if (s_demo_step == 0) { window_stack_push(s_card_win, false); }
  else if (s_demo_step == 1) { window_stack_remove(s_card_win, false); window_stack_remove(s_hole_win, false); }
  s_demo_step++;
}
static void demo_fill(void) {
  const char *names[] = { "Resume Westfield Links", "Westfield Links", "Hollow Oak Golf Club", "Nearest green" };
  const char *subs[] = { "Hole 7", "0.4 mi away", "3.2 mi away", "Any course, no hole data" };
  for (int i = 0; i < 4; i++) {
    strncpy(s_items[i].title, names[i], sizeof(s_items[i].title) - 1);
    strncpy(s_items[i].sub, subs[i], sizeof(s_items[i].sub) - 1);
  }
  s_item_count = 4;
  s_hole.have = true; s_hole.hole = 7; s_hole.hole_count = 18; s_hole.par = 4;
  s_hole.front = 141; s_hole.center = 152; s_hole.back = 166; s_hole.accuracy = 4;
  s_hole.strokes = 1; s_hole.shot = -1; s_hole.from_mark = 238; s_hole.units = 0;
  strncpy(s_hole.course, "Westfield Links", sizeof(s_hole.course) - 1);
  parse_card("1:4:5,2:3:3,3:5:6,4:4:4,5:4:5,6:3:3,7:4:1,8:5:0,9:4:0");
  s_card_current = 7;
  accel_tap_service_subscribe(demo_tap);
}
#endif

// ---------------------------------------------------------------- app

static void init(void) {
  s_font_big = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_BIG_72));
  s_font_med = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_MED_24));

  s_menu_win = window_create();
  window_set_window_handlers(s_menu_win, (WindowHandlers){ .load = menu_load, .unload = menu_unload });
  s_hole_win = window_create();
  window_set_click_config_provider(s_hole_win, hole_clicks);
  window_set_window_handlers(s_hole_win, (WindowHandlers){ .load = hole_load, .unload = hole_unload });
  s_card_win = window_create();
  window_set_window_handlers(s_card_win, (WindowHandlers){ .load = card_load, .unload = card_unload });

  app_message_register_inbox_received(inbox_received);
  app_message_open(1024, 64);

  window_stack_push(s_menu_win, true);
#ifdef DEMO
  demo_fill();
  window_stack_push(s_hole_win, false);
#endif
}

static void deinit(void) {
  window_destroy(s_card_win);
  window_destroy(s_hole_win);
  window_destroy(s_menu_win);
  fonts_unload_custom_font(s_font_big);
  fonts_unload_custom_font(s_font_med);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
