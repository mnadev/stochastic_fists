#include "guide_window.h"
#include "combos.h"
#include "draw.h"
#include "theme.h"

// Rows: the six punches and two defensive moves (by Move value), then the signals.
#define ROW_BELL     (MOVE_ROLL + 1)
#define ROW_CLAPPER  (MOVE_ROLL + 2)
#define NUM_ROWS     (MOVE_ROLL + 2)

static const char *const TAP_COUNTS[] = {
  "", "1 tap", "2 taps", "3 taps", "4 taps", "5 taps", "6 taps", "1 long buzz", "2 long buzzes",
};

static Window *s_window;
static MenuLayer *s_menu;
static ComboCall s_call;  // must outlive the vibration that plays it

static uint8_t row_to_item(uint16_t row) {
  return row + 1;
}

static uint16_t menu_num_rows(MenuLayer *menu, uint16_t section, void *data) {
  return NUM_ROWS;
}

static int16_t menu_cell_height(MenuLayer *menu, MenuIndex *index, void *data) {
  return theme_is_large(layer_get_bounds(menu_layer_get_layer(menu))) ? 54 : 44;
}

static int16_t menu_header_height(MenuLayer *menu, uint16_t section, void *data) {
  return PBL_IF_ROUND_ELSE(36, 24);
}

static void menu_draw_header(GContext *ctx, const Layer *cell, uint16_t section, void *data) {
  const GRect b = layer_get_bounds(cell);
  draw_text(ctx, "SELECT TO FEEL IT", fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
            GRect(0, b.size.h - 20, b.size.w, 18), GTextAlignmentCenter, COLOR_GOLD);
}

static void menu_draw_row(GContext *ctx, const Layer *cell, MenuIndex *index, void *data) {
  const GRect b = layer_get_bounds(cell);
  const bool large = b.size.h >= 54;
  const bool highlighted = menu_cell_layer_is_highlighted(cell);
  const uint8_t item = row_to_item(index->row);

  // Lit tiles on black; on black-and-white the highlight is white, so invert them.
  GColor face = PBL_IF_COLOR_ELSE(GColorWhite, highlighted ? GColorBlack : GColorWhite);
  GColor mark = PBL_IF_COLOR_ELSE(GColorBlack, highlighted ? GColorWhite : GColorBlack);
  const int tile = large ? 33 : 27;
  const int x = PBL_IF_ROUND_ELSE(b.size.w / 2 - 62, 8);
  const GRect tile_rect = GRect(x, (b.size.h - tile) / 2, tile, tile);
  if (move_is_punch(item)) {
    draw_die(ctx, tile_rect, item, face, mark);
  } else if (item == MOVE_SLIP || item == MOVE_ROLL) {
    draw_bars_tile(ctx, tile_rect, item == MOVE_ROLL ? 2 : 1,
                   PBL_IF_COLOR_ELSE(GColorChromeYellow, face), mark);
  } else if (item == ROW_BELL) {
    draw_bell_tile(ctx, tile_rect, face, mark);
  } else {
    draw_flutter_tile(ctx, tile_rect, face, mark);
  }

  const char *title = item == ROW_BELL ? "Bell" : item == ROW_CLAPPER ? "Clapper" : move_name(item);
  const char *subtitle = item == ROW_BELL ? "round start + end"
                       : item == ROW_CLAPPER ? "10 seconds left" : TAP_COUNTS[item];
  const GColor text = highlighted ? PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack) : COLOR_TEXT;
  const GColor muted = highlighted ? text : COLOR_MUTED;
  const int text_x = x + tile + 8;
  const GRect text_rect = GRect(text_x, b.size.h / 2 - (large ? 22 : 19), b.size.w - text_x - 4, 24);
  draw_text(ctx, title, fonts_get_system_font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
            text_rect, GTextAlignmentLeft, text);
  draw_text(ctx, subtitle, fonts_get_system_font(large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
            GRect(text_x, text_rect.origin.y + (large ? 24 : 19), text_rect.size.w, 20),
            GTextAlignmentLeft, muted);
}

static void menu_select(MenuLayer *menu, MenuIndex *index, void *data) {
  const uint8_t item = row_to_item(index->row);
  vibes_cancel();
  if (item == ROW_BELL) {
    vibes_enqueue_custom_pattern(VP_BELL);
  } else if (item == ROW_CLAPPER) {
    vibes_enqueue_custom_pattern(VP_FLUTTER);
  } else {
    BoxingCombo single = { .moves = { item }, .num_moves = 1 };
    combo_call_build(&single, &s_call);
    vibes_enqueue_custom_pattern(combo_call_pattern(&s_call));
  }
}

static void window_load(Window *window) {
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

static void window_unload(Window *window) {
  vibes_cancel();
  menu_layer_destroy(s_menu);
  window_destroy(s_window);
  s_window = NULL;
}

void guide_window_push(void) {
  if (s_window) {
    return;  // already open (a double press)
  }
  s_window = window_create();
  window_set_background_color(s_window, COLOR_BG);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);
}
