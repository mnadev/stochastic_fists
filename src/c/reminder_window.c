#include "reminder_window.h"
#include "combos.h"
#include "draw.h"
#include "theme.h"
#include "workout_window.h"

// An unanswered reminder closes the app after a minute.
#define DISMISS_AFTER_MS 60000

static Window *s_window;
static Layer *s_canvas;
static GBitmap *s_logo;
static AppTimer *s_dismiss_timer;
static WorkoutSettings *s_settings;
static int s_streak;

static char s_streak_text[24];
static char s_plan_text[32];

static void canvas_update(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const bool large = theme_is_large(bounds);
  const int hints_w = PBL_IF_ROUND_ELSE(0, 22);
  const int w = bounds.size.w - hints_w;
  const int cx = w / 2;

  graphics_context_set_fill_color(ctx, COLOR_BG);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  const GSize logo = s_logo ? gbitmap_get_bounds(s_logo).size : GSizeZero;
  int y = (bounds.size.h - logo.h - (large ? 92 : 76)) / 2;
  if (s_logo) {
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    graphics_draw_bitmap_in_rect(ctx, s_logo, GRect(cx - logo.w / 2, y, logo.w, logo.h));
    graphics_context_set_compositing_mode(ctx, GCompOpAssign);
    y += logo.h;
  }

  draw_text(ctx, "TIME TO TRAIN", fonts_get_system_font(large ? FONT_KEY_GOTHIC_28_BOLD
                                                              : FONT_KEY_GOTHIC_24_BOLD),
            GRect(0, y, w, 32), GTextAlignmentCenter, COLOR_TEXT);
  y += large ? 32 : 27;
  if (s_streak > 0) {
    snprintf(s_streak_text, sizeof(s_streak_text), "%d-DAY STREAK", s_streak);
  } else {
    snprintf(s_streak_text, sizeof(s_streak_text), "START A STREAK");
  }
  draw_text(ctx, s_streak_text, fonts_get_system_font(large ? FONT_KEY_GOTHIC_24_BOLD
                                                            : FONT_KEY_GOTHIC_18_BOLD),
            GRect(0, y, w, 26), GTextAlignmentCenter, COLOR_GOLD);
  y += large ? 28 : 22;

  char round_time[8];
  format_mmss(s_settings->round_secs, round_time, sizeof(round_time));
  snprintf(s_plan_text, sizeof(s_plan_text), "%d x %s \xc2\xb7 %s", s_settings->rounds,
           round_time, level_name(s_settings->level));
  draw_text(ctx, s_plan_text, fonts_get_system_font(large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
            GRect(0, y, w, 20), GTextAlignmentCenter, COLOR_MUTED);

  draw_play_button(ctx, draw_button_hint_point(bounds, BUTTON_ID_SELECT), large ? 11 : 9,
                   COLOR_RED, PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack));
}

static void leave_app(void) {
  window_stack_pop_all(true);
}

static void dismiss_cb(void *data) {
  s_dismiss_timer = NULL;
  leave_app();
}

static void select_click(ClickRecognizerRef recognizer, void *context) {
  workout_window_push(s_settings);
  window_stack_remove(s_window, false);
}

static void back_click(ClickRecognizerRef recognizer, void *context) {
  leave_app();
}

static void click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_single_click_subscribe(BUTTON_ID_BACK, back_click);
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_logo = gbitmap_create_with_resource(RESOURCE_ID_LOGO);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, canvas_update);
  layer_add_child(root, s_canvas);
}

static void window_appear(Window *window) {
  vibes_cancel();
  vibes_enqueue_custom_pattern(VP_BELL);
  light_enable_interaction();
}

static void window_unload(Window *window) {
  if (s_dismiss_timer) {
    app_timer_cancel(s_dismiss_timer);
    s_dismiss_timer = NULL;
  }
  layer_destroy(s_canvas);
  if (s_logo) {
    gbitmap_destroy(s_logo);
    s_logo = NULL;
  }
  window_destroy(s_window);
  s_window = NULL;
}

void reminder_window_push(WorkoutSettings *settings, int streak) {
  if (s_window) {
    return;
  }
  s_settings = settings;
  s_streak = streak;
  s_window = window_create();
  window_set_background_color(s_window, COLOR_BG);
  window_set_click_config_provider(s_window, click_config);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .appear = window_appear,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);
  s_dismiss_timer = app_timer_register(DISMISS_AFTER_MS, dismiss_cb, NULL);
}
