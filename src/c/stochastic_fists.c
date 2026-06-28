#include <pebble.h>
#include "combos.h"

#define PERSIST_ROUNDS_KEY 1
#define PERSIST_LENGTH_KEY 2
#define PERSIST_REST_KEY   3

#define INTER_PUNCH_GAP_MS 200
#define COMBO_DISPATCH_MIN_MS 2500
#define COMBO_DISPATCH_MAX_MS 4500
#define END_ROUND_WARNING_SEC 10

#define MIN_ROUNDS 1
#define MAX_ROUNDS 12
#define DEFAULT_ROUNDS 3
#define NUM_LENGTH_OPTIONS 3
#define NUM_REST_OPTIONS 3

// "Knockout Green" color scheme. Bright green pops on the dark round screen; a
// deeper green keeps contrast on white. B&W Pebbles fall back to black/white.
#define ACCENT_ON_DARK   PBL_IF_COLOR_ELSE(GColorGreen, GColorWhite)
#define ACCENT_ON_LIGHT  PBL_IF_COLOR_ELSE(GColorIslamicGreen, GColorBlack)
#define HILITE_BG        PBL_IF_COLOR_ELSE(GColorGreen, GColorBlack)
#define HILITE_FG        PBL_IF_COLOR_ELSE(GColorBlack, GColorWhite)

// Round/rest durations stay as natural time presets; rounds is a 1-by-1 counter.
static const int ROUND_LENGTHS[NUM_LENGTH_OPTIONS]  = { 60, 120, 180 };
static const int REST_LENGTHS[NUM_REST_OPTIONS]     = { 30, 60, 90 };

static Window *s_config_window;
static MenuLayer *s_config_menu;

static Window *s_round_window;
static TextLayer *s_timer_layer;
static TextLayer *s_combo_layer;
static TextLayer *s_paused_layer;
static TextLayer *s_round_label_layer;

static Window *s_rest_window;
static TextLayer *s_rest_timer_layer;
static TextLayer *s_rest_label_layer;
static TextLayer *s_rest_next_layer;

static AppTimer *s_tick_timer;   // 1s round countdown
static AppTimer *s_combo_timer;  // combo dispatcher
static AppTimer *s_punch_timer;  // punch iterator
static AppTimer *s_rest_timer;   // 1s rest countdown (separate so the rest
                                 // window's unload can never cancel a round timer)

static int s_rounds;
static int s_length_index;
static int s_rest_index;
static int s_total_rounds;
static int s_current_round;
static int s_seconds_remaining;
static int s_rest_seconds_remaining;
static bool s_paused;
static bool s_end_warning_fired;
static bool s_swallow_select;  // ignore the SELECT press that opened the round window
static const BoxingCombo *s_combo;
static int s_punch_index;

// text_layer_set_text() does not copy, so dynamic strings must persist.
static char s_timer_text[8];
static char s_round_label_text[16];
static char s_rest_timer_text[8];
static char s_rest_next_text[20];

static void cancel_timer(AppTimer **timer) {
  if (*timer) {
    app_timer_cancel(*timer);
    *timer = NULL;
  }
}

static void cancel_all_timers(void) {
  cancel_timer(&s_tick_timer);
  cancel_timer(&s_combo_timer);
  cancel_timer(&s_punch_timer);
  cancel_timer(&s_rest_timer);
}

static void format_time(int seconds, char *buf, size_t len) {
  if (seconds < 0) {
    seconds = 0;
  }
  snprintf(buf, len, "%02d:%02d", seconds / 60, seconds % 60);
}

static uint32_t random_dispatch_ms(void) {
  return COMBO_DISPATCH_MIN_MS + (rand() % (COMBO_DISPATCH_MAX_MS - COMBO_DISPATCH_MIN_MS + 1));
}

// --- Combo / punch engine ---

static void combo_timer_cb(void *data);
static void punch_timer_cb(void *data);

static void punch_timer_cb(void *data) {
  s_punch_timer = NULL;
  if (s_paused || !s_combo) {
    return;
  }

  const VibePattern *pattern = s_combo->patterns[s_punch_index];
  vibes_enqueue_custom_pattern(*pattern);
  s_punch_index++;

  if (s_punch_index < s_combo->num_punches) {
    // Wait for this pattern to finish playing before the next punch so the
    // combo's rhythm stays crisp regardless of how long each pattern is.
    uint32_t wait = vibe_pattern_total_ms(pattern) + INTER_PUNCH_GAP_MS;
    s_punch_timer = app_timer_register(wait, punch_timer_cb, NULL);
  } else {
    s_combo_timer = app_timer_register(random_dispatch_ms(), combo_timer_cb, NULL);
  }
}

static void combo_timer_cb(void *data) {
  s_combo_timer = NULL;
  if (s_paused) {
    return;
  }

  s_combo = combos_get_random();
  s_punch_index = 0;
  text_layer_set_text(s_combo_layer, s_combo->combo_text);
  s_punch_timer = app_timer_register(0, punch_timer_cb, NULL);
}

// --- Round / rest session ---

static void rest_window_push(void);
static void round_session_start(void);
static void workout_complete(void);

static void round_set_paused_ui(bool paused) {
  layer_set_hidden(text_layer_get_layer(s_round_label_layer), paused);
  layer_set_hidden(text_layer_get_layer(s_timer_layer), paused);
  layer_set_hidden(text_layer_get_layer(s_combo_layer), paused);
  layer_set_hidden(text_layer_get_layer(s_paused_layer), !paused);
}

static void round_timer_cb(void *data) {
  s_tick_timer = NULL;
  if (s_paused || s_seconds_remaining <= 0) {
    return;
  }

  s_seconds_remaining--;
  format_time(s_seconds_remaining, s_timer_text, sizeof(s_timer_text));
  text_layer_set_text(s_timer_layer, s_timer_text);

  if (s_seconds_remaining == END_ROUND_WARNING_SEC && !s_end_warning_fired) {
    s_end_warning_fired = true;
    vibes_enqueue_custom_pattern(VP_WARN);
  }

  if (s_seconds_remaining <= 0) {
    cancel_timer(&s_combo_timer);
    cancel_timer(&s_punch_timer);
    vibes_long_pulse();
    if (s_current_round < s_total_rounds) {
      rest_window_push();
    } else {
      workout_complete();
    }
    return;
  }

  s_tick_timer = app_timer_register(1000, round_timer_cb, NULL);
}

static void clear_swallow_select_cb(void *data) {
  s_swallow_select = false;
}

static void round_session_start(void) {
  s_seconds_remaining = ROUND_LENGTHS[s_length_index];
  s_end_warning_fired = false;
  s_paused = false;
  s_combo = NULL;
  round_set_paused_ui(false);

  // The button release that opened this window can leak through as a SELECT;
  // ignore selects briefly so the round does not start paused.
  s_swallow_select = true;
  app_timer_register(400, clear_swallow_select_cb, NULL);

  format_time(s_seconds_remaining, s_timer_text, sizeof(s_timer_text));
  text_layer_set_text(s_timer_layer, s_timer_text);

  snprintf(s_round_label_text, sizeof(s_round_label_text), "Round %d/%d",
           s_current_round, s_total_rounds);
  text_layer_set_text(s_round_label_layer, s_round_label_text);

  text_layer_set_text(s_combo_layer, quiet_time_is_active() ? "Quiet Time!" : "Get ready...");

  cancel_all_timers();
  s_tick_timer = app_timer_register(1000, round_timer_cb, NULL);
  s_combo_timer = app_timer_register(1200, combo_timer_cb, NULL);
}

static void round_toggle_pause(void) {
  if (s_paused) {
    s_paused = false;
    round_set_paused_ui(false);
    s_tick_timer = app_timer_register(1000, round_timer_cb, NULL);
    s_combo_timer = app_timer_register(random_dispatch_ms(), combo_timer_cb, NULL);
  } else {
    s_paused = true;
    cancel_all_timers();
    round_set_paused_ui(true);
  }
}

static void workout_complete(void) {
  vibes_enqueue_custom_pattern(VP_WARN);
  // Pop the round window; its unload cancels timers and we land on config.
  window_stack_pop(true);
}

static void round_select_click(ClickRecognizerRef recognizer, void *context) {
  if (s_swallow_select) {
    return;
  }
  round_toggle_pause();
}

static void round_click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, round_select_click);
}

static void round_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect b = layer_get_bounds(root);
  int w = b.size.w;
  int h = b.size.h;

  window_set_background_color(window, GColorBlack);

  int top = PBL_IF_RECT_ELSE(4, 14);
  int side = PBL_IF_RECT_ELSE(2, 16);
  int timer_y = h * 22 / 100;
  int combo_y = h * 56 / 100;

  s_round_label_layer = text_layer_create(GRect(0, top, w, 24));
  text_layer_set_background_color(s_round_label_layer, GColorClear);
  text_layer_set_text_color(s_round_label_layer, GColorWhite);
  text_layer_set_font(s_round_label_layer, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD));
  text_layer_set_text_alignment(s_round_label_layer, GTextAlignmentCenter);
  text_layer_set_text(s_round_label_layer, "Round 1/3");
  layer_add_child(root, text_layer_get_layer(s_round_label_layer));

  s_timer_layer = text_layer_create(GRect(0, timer_y, w, 48));
  text_layer_set_background_color(s_timer_layer, GColorClear);
  text_layer_set_text_color(s_timer_layer, GColorWhite);
  text_layer_set_font(s_timer_layer, fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD));
  text_layer_set_text_alignment(s_timer_layer, GTextAlignmentCenter);
  text_layer_set_text(s_timer_layer, "03:00");
  layer_add_child(root, text_layer_get_layer(s_timer_layer));

  s_combo_layer = text_layer_create(GRect(side, combo_y, w - 2 * side, h - combo_y - top));
  text_layer_set_background_color(s_combo_layer, GColorClear);
  text_layer_set_text_color(s_combo_layer, ACCENT_ON_DARK);
  text_layer_set_font(s_combo_layer, fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD));
  text_layer_set_text_alignment(s_combo_layer, GTextAlignmentCenter);
  text_layer_set_text(s_combo_layer, "Get ready...");
  layer_add_child(root, text_layer_get_layer(s_combo_layer));

  s_paused_layer = text_layer_create(GRect(0, h * 40 / 100, w, 40));
  text_layer_set_background_color(s_paused_layer, GColorBlack);
  text_layer_set_text_color(s_paused_layer, GColorWhite);
  text_layer_set_font(s_paused_layer, fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD));
  text_layer_set_text_alignment(s_paused_layer, GTextAlignmentCenter);
  text_layer_set_text(s_paused_layer, "PAUSED");
  layer_set_hidden(text_layer_get_layer(s_paused_layer), true);
  layer_add_child(root, text_layer_get_layer(s_paused_layer));
}

static void round_window_unload(Window *window) {
  cancel_all_timers();
  text_layer_destroy(s_round_label_layer);
  text_layer_destroy(s_timer_layer);
  text_layer_destroy(s_combo_layer);
  text_layer_destroy(s_paused_layer);
}

// --- Rest window ---

static void rest_timer_cb(void *data);

static void advance_after_rest(void) {
  cancel_timer(&s_rest_timer);
  window_stack_pop(true);  // remove rest window, revealing the round window
  if (s_current_round < s_total_rounds) {
    s_current_round++;
    round_session_start();
  } else {
    workout_complete();
  }
}

static void rest_timer_cb(void *data) {
  s_rest_timer = NULL;

  s_rest_seconds_remaining--;
  format_time(s_rest_seconds_remaining, s_rest_timer_text, sizeof(s_rest_timer_text));
  text_layer_set_text(s_rest_timer_layer, s_rest_timer_text);

  if (s_rest_seconds_remaining <= 0) {
    advance_after_rest();
    return;
  }

  s_rest_timer = app_timer_register(1000, rest_timer_cb, NULL);
}

static void rest_window_push(void) {
  s_rest_seconds_remaining = REST_LENGTHS[s_rest_index];
  if (!window_stack_contains_window(s_rest_window)) {
    window_stack_push(s_rest_window, true);
  }
}

static void rest_select_click(ClickRecognizerRef recognizer, void *context) {
  advance_after_rest();  // skip the rest
}

static void rest_back_click(ClickRecognizerRef recognizer, void *context) {
  cancel_timer(&s_rest_timer);
  window_stack_pop(true);  // rest
  window_stack_pop(true);  // round -> back to config
}

static void rest_click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, rest_select_click);
  window_single_click_subscribe(BUTTON_ID_BACK, rest_back_click);
}

static void rest_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect b = layer_get_bounds(root);
  int w = b.size.w;
  int h = b.size.h;

  window_set_background_color(window, GColorWhite);

  s_rest_label_layer = text_layer_create(GRect(0, h * 14 / 100, w, 30));
  text_layer_set_background_color(s_rest_label_layer, GColorClear);
  text_layer_set_text_color(s_rest_label_layer, ACCENT_ON_LIGHT);
  text_layer_set_font(s_rest_label_layer, fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD));
  text_layer_set_text_alignment(s_rest_label_layer, GTextAlignmentCenter);
  text_layer_set_text(s_rest_label_layer, "REST");
  layer_add_child(root, text_layer_get_layer(s_rest_label_layer));

  s_rest_timer_layer = text_layer_create(GRect(0, h * 40 / 100, w, 48));
  text_layer_set_background_color(s_rest_timer_layer, GColorClear);
  text_layer_set_text_color(s_rest_timer_layer, GColorBlack);
  text_layer_set_font(s_rest_timer_layer, fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD));
  text_layer_set_text_alignment(s_rest_timer_layer, GTextAlignmentCenter);
  format_time(s_rest_seconds_remaining, s_rest_timer_text, sizeof(s_rest_timer_text));
  text_layer_set_text(s_rest_timer_layer, s_rest_timer_text);
  layer_add_child(root, text_layer_get_layer(s_rest_timer_layer));

  s_rest_next_layer = text_layer_create(GRect(0, h * 72 / 100, w, 24));
  text_layer_set_background_color(s_rest_next_layer, GColorClear);
  text_layer_set_text_color(s_rest_next_layer, GColorBlack);
  text_layer_set_font(s_rest_next_layer, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD));
  text_layer_set_text_alignment(s_rest_next_layer, GTextAlignmentCenter);
  snprintf(s_rest_next_text, sizeof(s_rest_next_text), "Next: Round %d/%d",
           s_current_round + 1, s_total_rounds);
  text_layer_set_text(s_rest_next_layer, s_rest_next_text);
  layer_add_child(root, text_layer_get_layer(s_rest_next_layer));

  cancel_timer(&s_rest_timer);
  s_rest_timer = app_timer_register(1000, rest_timer_cb, NULL);
}

static void rest_window_unload(Window *window) {
  cancel_timer(&s_rest_timer);
  text_layer_destroy(s_rest_label_layer);
  text_layer_destroy(s_rest_timer_layer);
  text_layer_destroy(s_rest_next_layer);
}

// --- Config window ---

typedef enum {
  MenuRowRounds = 0,
  MenuRowLength,
  MenuRowRest,
  MenuRowStart,
  MenuRowCount
} ConfigMenuRow;

static uint16_t config_menu_get_num_rows(MenuLayer *menu, uint16_t section_index, void *data) {
  return MenuRowCount;
}

static int16_t config_menu_get_header_height(MenuLayer *menu, uint16_t section_index, void *data) {
  return MENU_CELL_BASIC_HEADER_HEIGHT;
}

static void config_menu_draw_header(GContext *ctx, const Layer *cell, uint16_t section, void *data) {
  int rounds = s_rounds;
  int total = rounds * ROUND_LENGTHS[s_length_index] +
              (rounds - 1) * REST_LENGTHS[s_rest_index];
  char header[24];
  snprintf(header, sizeof(header), "Workout: %d:%02d", total / 60, total % 60);
  menu_cell_basic_header_draw(ctx, cell, header);
}

static void config_menu_draw_row(GContext *ctx, const Layer *cell, MenuIndex *index, void *data) {
  graphics_context_set_text_color(ctx, menu_cell_layer_is_highlighted(cell) ? HILITE_FG : GColorBlack);

  char subtitle[16];
  switch (index->row) {
    case MenuRowRounds:
      snprintf(subtitle, sizeof(subtitle), "%d", s_rounds);
      menu_cell_basic_draw(ctx, cell, "Rounds", subtitle, NULL);
      break;
    case MenuRowLength: {
      int secs = ROUND_LENGTHS[s_length_index];
      snprintf(subtitle, sizeof(subtitle), "%d:%02d", secs / 60, secs % 60);
      menu_cell_basic_draw(ctx, cell, "Round Length", subtitle, NULL);
      break;
    }
    case MenuRowRest: {
      int secs = REST_LENGTHS[s_rest_index];
      snprintf(subtitle, sizeof(subtitle), "%d sec", secs);
      menu_cell_basic_draw(ctx, cell, "Rest Length", subtitle, NULL);
      break;
    }
    case MenuRowStart:
      menu_cell_basic_draw(ctx, cell, "Start Workout", NULL, NULL);
      break;
    default:
      break;
  }
}

static void config_menu_select(MenuLayer *menu, MenuIndex *index, void *data) {
  switch (index->row) {
    case MenuRowRounds:
      s_rounds = (s_rounds >= MAX_ROUNDS) ? MIN_ROUNDS : s_rounds + 1;
      persist_write_int(PERSIST_ROUNDS_KEY, s_rounds);
      menu_layer_reload_data(menu);
      break;
    case MenuRowLength:
      s_length_index = (s_length_index + 1) % NUM_LENGTH_OPTIONS;
      persist_write_int(PERSIST_LENGTH_KEY, s_length_index);
      menu_layer_reload_data(menu);
      break;
    case MenuRowRest:
      s_rest_index = (s_rest_index + 1) % NUM_REST_OPTIONS;
      persist_write_int(PERSIST_REST_KEY, s_rest_index);
      menu_layer_reload_data(menu);
      break;
    case MenuRowStart:
      s_total_rounds = s_rounds;
      s_current_round = 1;
      window_stack_push(s_round_window, true);
      round_session_start();
      break;
    default:
      break;
  }
}

static void config_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);

  s_config_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_config_menu, NULL, (MenuLayerCallbacks) {
    .get_num_rows = config_menu_get_num_rows,
    .get_header_height = config_menu_get_header_height,
    .draw_header = config_menu_draw_header,
    .draw_row = config_menu_draw_row,
    .select_click = config_menu_select,
  });
  menu_layer_set_normal_colors(s_config_menu, GColorWhite, GColorBlack);
  menu_layer_set_highlight_colors(s_config_menu, HILITE_BG, HILITE_FG);
  menu_layer_set_click_config_onto_window(s_config_menu, window);
  layer_add_child(root, menu_layer_get_layer(s_config_menu));
}

static void config_window_unload(Window *window) {
  menu_layer_destroy(s_config_menu);
}

static int clamp_index(int value, int count) {
  if (value < 0 || value >= count) {
    return 0;
  }
  return value;
}

static void load_persisted_settings(void) {
  s_rounds = DEFAULT_ROUNDS;
  s_length_index = 2;  // default 3:00
  s_rest_index = 1;    // default 60s
  if (persist_exists(PERSIST_ROUNDS_KEY)) {
    int v = persist_read_int(PERSIST_ROUNDS_KEY);
    s_rounds = (v < MIN_ROUNDS || v > MAX_ROUNDS) ? DEFAULT_ROUNDS : v;
  }
  if (persist_exists(PERSIST_LENGTH_KEY)) {
    s_length_index = clamp_index(persist_read_int(PERSIST_LENGTH_KEY), NUM_LENGTH_OPTIONS);
  }
  if (persist_exists(PERSIST_REST_KEY)) {
    s_rest_index = clamp_index(persist_read_int(PERSIST_REST_KEY), NUM_REST_OPTIONS);
  }
}

static void init(void) {
  srand(time(NULL));
  load_persisted_settings();

  s_config_window = window_create();
  window_set_window_handlers(s_config_window, (WindowHandlers) {
    .load = config_window_load,
    .unload = config_window_unload,
  });

  s_round_window = window_create();
  window_set_click_config_provider(s_round_window, round_click_config);
  window_set_window_handlers(s_round_window, (WindowHandlers) {
    .load = round_window_load,
    .unload = round_window_unload,
  });

  s_rest_window = window_create();
  window_set_click_config_provider(s_rest_window, rest_click_config);
  window_set_window_handlers(s_rest_window, (WindowHandlers) {
    .load = rest_window_load,
    .unload = rest_window_unload,
  });

  window_stack_push(s_config_window, false);
}

static void deinit(void) {
  cancel_all_timers();
  window_destroy(s_config_window);
  window_destroy(s_round_window);
  window_destroy(s_rest_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
