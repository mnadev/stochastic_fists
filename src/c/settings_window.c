#include "settings_window.h"
#include "app.h"
#include "combos.h"
#include "draw.h"
#include "history_window.h"
#include "theme.h"

// Every row of the menu, in order. Sections group them: the workout, the
// daily reminder, and progress.
typedef enum {
  ITEM_ROUNDS = 0,
  ITEM_ROUND_TIME,
  ITEM_REST_TIME,
  ITEM_LEVEL,
  ITEM_REMINDER,
  ITEM_REMINDER_TIME,
  ITEM_HISTORY,
  ITEM_COUNT
} Item;

#if HAS_HISTORY_SCREEN
static const uint8_t SECTION_FIRST_ITEM[] = { ITEM_ROUNDS, ITEM_REMINDER, ITEM_HISTORY, ITEM_COUNT };
#else
static const uint8_t SECTION_FIRST_ITEM[] = { ITEM_ROUNDS, ITEM_REMINDER, ITEM_HISTORY };
#endif
#define NUM_SECTIONS (ARRAY_LENGTH(SECTION_FIRST_ITEM) - 1)

static const char *const ITEM_LABELS[ITEM_COUNT] = {
  "Rounds", "Round time", "Rest time", "Level", "Reminder", "Time", "History",
};
static const char *const ITEM_TITLES[ITEM_COUNT] = {
  "ROUNDS", "ROUND TIME", "REST TIME", "LEVEL", "", "REMINDER", "",
};

static WorkoutSettings *s_settings;

static Window *s_list_window;
static MenuLayer *s_menu;

static Window *s_picker_window;
static Layer *s_picker_canvas;
static Item s_item;
static WorkoutSettings s_before;  // the settings when the picker opened

static char s_value_text[16];
static char s_total_text[24];

static GFont font(const char *key) {
  return fonts_get_system_font(key);
}

static Item item_at(const MenuIndex *index) {
  return SECTION_FIRST_ITEM[index->section] + index->row;
}

static void format_item(Item item, char *buf, size_t len) {
  switch (item) {
    case ITEM_ROUNDS:
      snprintf(buf, len, "%d", s_settings->rounds);
      break;
    case ITEM_ROUND_TIME:
      format_mmss(s_settings->round_secs, buf, len);
      break;
    case ITEM_REST_TIME:
      format_mmss(s_settings->rest_secs, buf, len);
      break;
    case ITEM_LEVEL:
      snprintf(buf, len, "%s", level_name(s_settings->level));
      break;
    case ITEM_REMINDER:
      snprintf(buf, len, "%s", s_settings->reminder_on ? "On" : "Off");
      break;
    case ITEM_REMINDER_TIME:
      format_clock(s_settings->reminder_min, clock_is_24h_style(), buf, len);
      break;
    default:
      // The streak doesn't fit beside the label; the History screen shows it.
      snprintf(buf, len, "This week");
      break;
  }
}

static void format_total(void) {
  char total[8];
  format_mmss(settings_total_secs(s_settings), total, sizeof(total));
  snprintf(s_total_text, sizeof(s_total_text), "TOTAL %s", total);
}

// --- Picker: one value, big, changed with Up/Down ---

static void draw_picker_value(GContext *ctx, GRect box, bool large) {
  format_item(s_item, s_value_text, sizeof(s_value_text));
  if (s_item == ITEM_LEVEL) {
    draw_text(ctx, s_value_text, font(large ? FONT_KEY_BITHAM_30_BLACK : FONT_KEY_GOTHIC_28_BOLD),
              GRect(box.origin.x, box.origin.y + (large ? 4 : 8), box.size.w, 40),
              GTextAlignmentCenter, COLOR_TEXT);
  } else if (s_item == ITEM_REMINDER_TIME && !clock_is_24h_style()) {
    draw_text(ctx, s_value_text, font(FONT_KEY_LECO_26_BOLD_NUMBERS_AM_PM),
              GRect(box.origin.x, box.origin.y + 10, box.size.w, 34), GTextAlignmentCenter,
              COLOR_TEXT);
  } else {
    draw_text(ctx, s_value_text, font(FONT_KEY_LECO_42_NUMBERS), box, GTextAlignmentCenter,
              COLOR_TEXT);
  }
}

static void picker_update(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const bool large = theme_is_large(bounds);
  const int w = bounds.size.w;
  const int cx = w / 2;

  graphics_context_set_fill_color(ctx, COLOR_BG);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  int y = PBL_IF_ROUND_ELSE(22, 12) + (large ? 10 : 0);
  draw_text(ctx, ITEM_TITLES[s_item], font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
            GRect(0, y, w, 26), GTextAlignmentCenter, COLOR_MUTED);
  y += large ? 40 : 32;

  // Arrows above and below the value show it can be changed.
  draw_triangle(ctx, GPoint(cx - 8, y + 6), GPoint(cx + 8, y + 6), GPoint(cx, y - 2), COLOR_GOLD);
  y += 8;
  draw_picker_value(ctx, GRect(0, y, w, 50), large);
  y += 54;
  draw_triangle(ctx, GPoint(cx - 8, y), GPoint(cx + 8, y), GPoint(cx, y + 8), COLOR_GOLD);
  y += large ? 22 : 16;

  const char *footer = s_total_text;
  if (s_item == ITEM_LEVEL) {
    footer = level_description(s_settings->level);
  } else if (s_item == ITEM_REMINDER_TIME) {
    footer = "SKIPS DAYS YOU TRAIN";
  } else {
    format_total();
  }
  // Up to two lines, for the level descriptions.
  const int inset = PBL_IF_ROUND_ELSE(24, 6);
  draw_text(ctx, footer, font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD),
            GRect(inset, y, w - 2 * inset, large ? 44 : 36), GTextAlignmentCenter, COLOR_GOLD);
}

static void picker_step(int direction) {
  switch (s_item) {
    case ITEM_ROUNDS:
      s_settings->rounds = settings_step(s_settings->rounds, direction, ROUNDS_MIN, ROUNDS_MAX);
      break;
    case ITEM_ROUND_TIME:
      s_settings->round_secs = settings_step(s_settings->round_secs, direction * ROUND_SECS_STEP,
                                             ROUND_SECS_MIN, ROUND_SECS_MAX);
      break;
    case ITEM_REST_TIME:
      s_settings->rest_secs = settings_step(s_settings->rest_secs, direction * REST_SECS_STEP,
                                            REST_SECS_MIN, REST_SECS_MAX);
      break;
    case ITEM_LEVEL:
      s_settings->level = settings_step(s_settings->level, direction, LEVEL_BEGINNER, LEVEL_PRO);
      break;
    case ITEM_REMINDER_TIME:
      s_settings->reminder_min = settings_step_reminder(s_settings->reminder_min, direction);
      break;
    default:
      break;
  }
  layer_mark_dirty(s_picker_canvas);
}

static void picker_up(ClickRecognizerRef recognizer, void *context) {
  picker_step(1);
}

static void picker_down(ClickRecognizerRef recognizer, void *context) {
  picker_step(-1);
}

static void picker_select(ClickRecognizerRef recognizer, void *context) {
  window_stack_pop(true);
}

static void picker_click_config(void *context) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 120, picker_up);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 120, picker_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, picker_select);
}

static void picker_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_picker_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_picker_canvas, picker_update);
  layer_add_child(root, s_picker_canvas);
}

static bool same_settings(const WorkoutSettings *a, const WorkoutSettings *b) {
  return a->rounds == b->rounds && a->round_secs == b->round_secs &&
         a->rest_secs == b->rest_secs && a->level == b->level &&
         a->reminder_on == b->reminder_on && a->reminder_min == b->reminder_min;
}

// Both SELECT and BACK keep the new value.
static void picker_unload(Window *window) {
  if (!same_settings(&s_before, s_settings)) {
    app_settings_changed();
  }
  layer_destroy(s_picker_canvas);
  window_destroy(s_picker_window);
  s_picker_window = NULL;
}

static void picker_push(Item item) {
  if (s_picker_window) {
    return;  // already open (a double press)
  }
  s_item = item;
  s_before = *s_settings;
  s_picker_window = window_create();
  window_set_background_color(s_picker_window, COLOR_BG);
  window_set_click_config_provider(s_picker_window, picker_click_config);
  window_set_window_handlers(s_picker_window, (WindowHandlers) {
    .load = picker_load,
    .unload = picker_unload,
  });
  window_stack_push(s_picker_window, true);
}

// --- The menu ---

static uint16_t menu_num_sections(MenuLayer *menu, void *data) {
  return NUM_SECTIONS;
}

static uint16_t menu_num_rows(MenuLayer *menu, uint16_t section, void *data) {
  return SECTION_FIRST_ITEM[section + 1] - SECTION_FIRST_ITEM[section];
}

static int16_t menu_cell_height(MenuLayer *menu, MenuIndex *index, void *data) {
  return theme_is_large(layer_get_bounds(menu_layer_get_layer(menu))) ? 60 : 50;
}

static int16_t menu_header_height(MenuLayer *menu, uint16_t section, void *data) {
  return section == 0 ? PBL_IF_ROUND_ELSE(36, 26) : 26;
}

static void menu_draw_header(GContext *ctx, const Layer *cell, uint16_t section, void *data) {
  const GRect b = layer_get_bounds(cell);
  const char *title = section == 1 ? "DAILY REMINDER" : "PROGRESS";
  if (section == 0) {
    format_total();
    title = s_total_text;
  }
  draw_text(ctx, title, font(FONT_KEY_GOTHIC_14_BOLD), GRect(0, b.size.h - 22, b.size.w, 18),
            GTextAlignmentCenter, COLOR_GOLD);
}

static void menu_draw_row(GContext *ctx, const Layer *cell, MenuIndex *index, void *data) {
  const GRect b = layer_get_bounds(cell);
  const bool large = b.size.h >= 60;
  const bool highlighted = menu_cell_layer_is_highlighted(cell);
  const GColor color = highlighted ? PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack) : COLOR_TEXT;
  const int inset = PBL_IF_ROUND_ELSE(24, 10);
  const int mid = b.size.h / 2;
  const Item item = item_at(index);
  // Numbers read big; words get a smaller font so they fit beside the label.
  const bool wordy = item == ITEM_LEVEL || item == ITEM_REMINDER || item == ITEM_HISTORY;

  draw_text(ctx, ITEM_LABELS[item], font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
            GRect(inset, mid - (large ? 17 : 14), b.size.w - inset * 2, 26), GTextAlignmentLeft,
            highlighted ? color : COLOR_MUTED);
  format_item(item, s_value_text, sizeof(s_value_text));
  const char *value_font = wordy ? (large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD)
                                 : (large ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD);
  const int value_top = wordy ? (large ? 17 : 14) : (large ? 20 : 17);
  draw_text(ctx, s_value_text, font(value_font),
            GRect(inset, mid - value_top, b.size.w - inset * 2, 32), GTextAlignmentRight, color);
}

static void menu_select(MenuLayer *menu, MenuIndex *index, void *data) {
  const Item item = item_at(index);
  if (item == ITEM_REMINDER) {
    s_settings->reminder_on = !s_settings->reminder_on;
    app_settings_changed();
    menu_layer_reload_data(menu);
  } else if (item == ITEM_HISTORY) {
#if HAS_HISTORY_SCREEN
    history_window_push();
#endif
  } else {
    picker_push(item);
  }
}

static void list_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks) {
    .get_num_sections = menu_num_sections,
    .get_num_rows = menu_num_rows,
    .get_cell_height = menu_cell_height,
    .get_header_height = menu_header_height,
    .draw_header = menu_draw_header,
    .draw_row = menu_draw_row,
    .select_click = menu_select,
  });
  menu_layer_set_normal_colors(s_menu, COLOR_BG, COLOR_TEXT);
  menu_layer_set_highlight_colors(s_menu, COLOR_RED, PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack));
  menu_layer_set_click_config_onto_window(s_menu, window);
  layer_add_child(root, menu_layer_get_layer(s_menu));
}

static void list_appear(Window *window) {
  menu_layer_reload_data(s_menu);
}

static void list_unload(Window *window) {
  menu_layer_destroy(s_menu);
  window_destroy(s_list_window);
  s_list_window = NULL;
}

void settings_window_push(WorkoutSettings *settings) {
  if (s_list_window) {
    return;  // already open (a double press)
  }
  s_settings = settings;
  s_list_window = window_create();
  window_set_background_color(s_list_window, COLOR_BG);
  window_set_window_handlers(s_list_window, (WindowHandlers) {
    .load = list_load,
    .appear = list_appear,
    .unload = list_unload,
  });
  window_stack_push(s_list_window, true);
}
