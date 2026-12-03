#include "home_window.h"
#include "draw.h"
#include "guide_window.h"
#include "settings_window.h"
#include "theme.h"
#include "workout_window.h"

static Window *s_window;
static Layer *s_canvas;
static GBitmap *s_logo;
static WorkoutSettings *s_settings;

static char s_plan_text[16];
static char s_detail_text[32];

static GFont font(const char *key) {
  return fonts_get_system_font(key);
}

static void canvas_update(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const bool large = theme_is_large(bounds);

  graphics_context_set_fill_color(ctx, COLOR_BG);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  // Content is centered in the space left of the button hints.
  const int hints_w = PBL_IF_ROUND_ELSE(0, 22);
  const int cx = (bounds.size.w - hints_w) / 2;
  const int text_w = bounds.size.w - hints_w - 8;
  const int text_x = cx - text_w / 2;

  // The whole stack (logo, wordmark, plan, detail) is centered vertically.
  const GSize logo = s_logo ? gbitmap_get_bounds(s_logo).size : GSizeZero;
  const int stack_h = logo.h + (large ? 112 : 93);
  int y = (bounds.size.h - stack_h) / 2;
  if (s_logo) {
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    graphics_draw_bitmap_in_rect(ctx, s_logo, GRect(cx - logo.w / 2, y, logo.w, logo.h));
    graphics_context_set_compositing_mode(ctx, GCompOpAssign);
    y += logo.h + 2;
  }

  draw_text(ctx, "STOCHASTIC", font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD),
            GRect(text_x, y - 1, text_w, 20), GTextAlignmentCenter, COLOR_RED);
  y += large ? 12 : 8;
  draw_text(ctx, "FISTS", font(FONT_KEY_BITHAM_30_BLACK), GRect(text_x, y, text_w, 36),
            GTextAlignmentCenter, COLOR_TEXT);
  y += large ? 50 : 44;

  char round_time[8];
  format_mmss(s_settings->round_secs, round_time, sizeof(round_time));
  snprintf(s_plan_text, sizeof(s_plan_text), "%d x %s", s_settings->rounds, round_time);
  draw_text(ctx, s_plan_text, font(large ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD),
            GRect(text_x, y - 6, text_w, 30), GTextAlignmentCenter, COLOR_TEXT);
  y += large ? 28 : 23;

  if (quiet_time_is_active()) {
    snprintf(s_detail_text, sizeof(s_detail_text), "QUIET TIME: NO BUZZ");
  } else {
    char rest[8];
    char total[8];
    format_mmss(s_settings->rest_secs, rest, sizeof(rest));
    format_mmss(settings_total_secs(s_settings), total, sizeof(total));
    // The round screen is too narrow down here to spell out "total".
    snprintf(s_detail_text, sizeof(s_detail_text), PBL_IF_ROUND_ELSE("%s rest \xc2\xb7 %s",
             "%s rest \xc2\xb7 %s total"), rest, total);
  }
  draw_text(ctx, s_detail_text, font(large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
            GRect(text_x, y, text_w, 20), GTextAlignmentCenter,
            quiet_time_is_active() ? COLOR_GOLD : COLOR_MUTED);

  // Button hints: guide on Up, fight on Select, settings on Down.
  const int r = large ? 11 : 9;
  draw_help_button(ctx, draw_button_hint_point(bounds, BUTTON_ID_UP), r - 2, COLOR_MUTED);
  draw_play_button(ctx, draw_button_hint_point(bounds, BUTTON_ID_SELECT), r, COLOR_RED,
                   PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack));
  draw_menu_button(ctx, draw_button_hint_point(bounds, BUTTON_ID_DOWN), r, COLOR_MUTED);
}

static void select_click(ClickRecognizerRef recognizer, void *context) {
  workout_window_push(s_settings);
}

static void up_click(ClickRecognizerRef recognizer, void *context) {
  guide_window_push();
}

static void down_click(ClickRecognizerRef recognizer, void *context) {
  settings_window_push(s_settings);
}

static void click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_single_click_subscribe(BUTTON_ID_UP, up_click);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click);
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_logo = gbitmap_create_with_resource(RESOURCE_ID_LOGO);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, canvas_update);
  layer_add_child(root, s_canvas);
}

static void window_appear(Window *window) {
  layer_mark_dirty(s_canvas);  // settings may have changed
}

static void window_unload(Window *window) {
  layer_destroy(s_canvas);
  if (s_logo) {
    gbitmap_destroy(s_logo);
    s_logo = NULL;
  }
  window_destroy(s_window);
  s_window = NULL;
}

void home_window_push(WorkoutSettings *settings) {
  s_settings = settings;
  s_window = window_create();
  window_set_background_color(s_window, COLOR_BG);
  window_set_click_config_provider(s_window, click_config);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .appear = window_appear,
    .unload = window_unload,
  });
  window_stack_push(s_window, false);
}
