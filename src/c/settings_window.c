#include "settings_window.h"
#include "draw.h"
#include "theme.h"

typedef enum {
  FIELD_ROUNDS = 0,
  FIELD_ROUND_TIME,
  FIELD_REST_TIME,
  FIELD_COUNT
} Field;

static const char *const FIELD_LABELS[FIELD_COUNT] = { "Rounds", "Round time", "Rest time" };
static const char *const FIELD_TITLES[FIELD_COUNT] = { "ROUNDS", "ROUND TIME", "REST TIME" };

static WorkoutSettings *s_settings;

static Window *s_list_window;
static MenuLayer *s_menu;

static Window *s_picker_window;
static Layer *s_picker_canvas;
static Field s_field;

static char s_value_text[8];
static char s_total_text[24];

static GFont font(const char *key) {
  return fonts_get_system_font(key);
}

static void format_field(Field field, char *buf, size_t len) {
  switch (field) {
    case FIELD_ROUNDS:
      snprintf(buf, len, "%d", s_settings->rounds);
      break;
    case FIELD_ROUND_TIME:
      format_mmss(s_settings->round_secs, buf, len);
      break;
    default:
      format_mmss(s_settings->rest_secs, buf, len);
      break;
  }
}

static void format_total(void) {
  char total[8];
  format_mmss(settings_total_secs(s_settings), total, sizeof(total));
  snprintf(s_total_text, sizeof(s_total_text), "TOTAL %s", total);
}

// --- Picker: one value, big, changed with Up/Down ---

static void picker_update(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const bool large = theme_is_large(bounds);
  const int w = bounds.size.w;
  const int cx = w / 2;

  graphics_context_set_fill_color(ctx, COLOR_BG);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  int y = PBL_IF_ROUND_ELSE(22, 12) + (large ? 10 : 0);
  draw_text(ctx, FIELD_TITLES[s_field], font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
            GRect(0, y, w, 26), GTextAlignmentCenter, COLOR_MUTED);
  y += large ? 40 : 32;

  // Arrows above and below the value show it can be changed.
  draw_triangle(ctx, GPoint(cx - 8, y + 6), GPoint(cx + 8, y + 6), GPoint(cx, y - 2), COLOR_GOLD);
  y += 8;
  format_field(s_field, s_value_text, sizeof(s_value_text));
  draw_text(ctx, s_value_text, font(FONT_KEY_LECO_42_NUMBERS), GRect(0, y, w, 50),
            GTextAlignmentCenter, COLOR_TEXT);
  y += 54;
  draw_triangle(ctx, GPoint(cx - 8, y), GPoint(cx + 8, y), GPoint(cx, y + 8), COLOR_GOLD);
  y += large ? 22 : 16;

  format_total();
  draw_text(ctx, s_total_text, font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD),
            GRect(0, y, w, 20), GTextAlignmentCenter, COLOR_GOLD);
}

static void picker_step(int direction) {
  switch (s_field) {
    case FIELD_ROUNDS:
      s_settings->rounds = settings_step(s_settings->rounds, direction, ROUNDS_MIN, ROUNDS_MAX);
      break;
    case FIELD_ROUND_TIME:
      s_settings->round_secs = settings_step(s_settings->round_secs, direction * ROUND_SECS_STEP,
                                             ROUND_SECS_MIN, ROUND_SECS_MAX);
      break;
    default:
      s_settings->rest_secs = settings_step(s_settings->rest_secs, direction * REST_SECS_STEP,
                                            REST_SECS_MIN, REST_SECS_MAX);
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

// Both SELECT and BACK keep the new value.
static void picker_unload(Window *window) {
  settings_save(s_settings);
  layer_destroy(s_picker_canvas);
  window_destroy(s_picker_window);
  s_picker_window = NULL;
}

static void picker_push(Field field) {
  if (s_picker_window) {
    return;  // already open (a double press)
  }
  s_field = field;
  s_picker_window = window_create();
  window_set_background_color(s_picker_window, COLOR_BG);
  window_set_click_config_provider(s_picker_window, picker_click_config);
  window_set_window_handlers(s_picker_window, (WindowHandlers) {
    .load = picker_load,
    .unload = picker_unload,
  });
  window_stack_push(s_picker_window, true);
}

// --- List of the three settings ---

static uint16_t menu_num_rows(MenuLayer *menu, uint16_t section, void *data) {
  return FIELD_COUNT;
}

static int16_t menu_cell_height(MenuLayer *menu, MenuIndex *index, void *data) {
  return theme_is_large(layer_get_bounds(menu_layer_get_layer(menu))) ? 60 : 50;
}

static int16_t menu_header_height(MenuLayer *menu, uint16_t section, void *data) {
  return PBL_IF_ROUND_ELSE(36, 26);
}

static void menu_draw_header(GContext *ctx, const Layer *cell, uint16_t section, void *data) {
  const GRect b = layer_get_bounds(cell);
  format_total();
  draw_text(ctx, s_total_text, font(FONT_KEY_GOTHIC_14_BOLD),
            GRect(0, b.size.h - 22, b.size.w, 18), GTextAlignmentCenter, COLOR_GOLD);
}

static void menu_draw_row(GContext *ctx, const Layer *cell, MenuIndex *index, void *data) {
  const GRect b = layer_get_bounds(cell);
  const bool large = b.size.h >= 60;
  const bool highlighted = menu_cell_layer_is_highlighted(cell);
  const GColor color = highlighted ? PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack) : COLOR_TEXT;
  const int inset = PBL_IF_ROUND_ELSE(24, 10);
  const int mid = b.size.h / 2;

  format_field(index->row, s_value_text, sizeof(s_value_text));
  draw_text(ctx, FIELD_LABELS[index->row], font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
            GRect(inset, mid - (large ? 17 : 14), b.size.w - inset * 2, 26), GTextAlignmentLeft,
            highlighted ? color : COLOR_MUTED);
  draw_text(ctx, s_value_text, font(large ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD),
            GRect(inset, mid - (large ? 20 : 17), b.size.w - inset * 2, 32), GTextAlignmentRight,
            color);
}

static void menu_select(MenuLayer *menu, MenuIndex *index, void *data) {
  picker_push(index->row);
}

static void list_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks) {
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
