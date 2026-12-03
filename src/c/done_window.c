#include "done_window.h"
#include "draw.h"
#include "theme.h"

static Window *s_window;
static Layer *s_canvas;
static Session s_result;
static int s_streak;

static char s_rounds_text[8];
static char s_time_text[8];
static char s_combos_text[8];
static char s_punches_text[8];
static char s_avg_bpm_text[8];
static char s_peak_bpm_text[8];
static char s_subtitle_text[20];

// Confetti for a finished workout, in a fixed pattern as percentages of the
// screen. It frames the title and stays out of the stats below it.
static const uint8_t CONFETTI[][2] = {
  { 7, 5 }, { 17, 14 }, { 25, 4 }, { 75, 4 }, { 83, 14 }, { 93, 6 },
  { 9, 23 }, { 21, 21 }, { 91, 22 }, { 79, 21 }, { 4, 40 }, { 96, 41 },
};

static void draw_confetti(GContext *ctx, GRect bounds) {
  const GColor colors[] = { COLOR_RED, COLOR_GOLD, COLOR_TEXT };
  for (unsigned i = 0; i < ARRAY_LENGTH(CONFETTI); i++) {
    GPoint p = GPoint(bounds.size.w * CONFETTI[i][0] / 100, bounds.size.h * CONFETTI[i][1] / 100);
    graphics_context_set_fill_color(ctx, colors[i % ARRAY_LENGTH(colors)]);
    if (i % 2) {
      graphics_fill_circle(ctx, p, 2);
    } else {
      graphics_fill_rect(ctx, GRect(p.x - 2, p.y - 2, 4, 4), 0, GCornerNone);
    }
  }
}

// A value with its label underneath; `top` is where the value's box starts.
static void draw_stat(GContext *ctx, GPoint top, const char *value, const char *label,
                      bool large) {
  GFont value_font = fonts_get_system_font(large ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD);
  draw_text(ctx, value, value_font, GRect(top.x - 40, top.y, 80, 32), GTextAlignmentCenter,
            COLOR_TEXT);
  draw_text(ctx, label, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
            GRect(top.x - 40, top.y + (large ? 28 : 23), 80, 18), GTextAlignmentCenter,
            COLOR_MUTED);
}

static void canvas_update(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const bool large = theme_is_large(bounds);
  const int w = bounds.size.w;
  const int cx = w / 2;

  graphics_context_set_fill_color(ctx, COLOR_BG);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  if (s_result.completed) {
    draw_confetti(ctx, bounds);
  }

  int y = PBL_IF_ROUND_ELSE(6, 2) + (large ? 12 : 0);
  if (s_result.completed) {
    draw_text(ctx, "KO!", fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD), GRect(0, y, w, 50),
              GTextAlignmentCenter, COLOR_GOLD);
  } else {
    draw_text(ctx, "STOPPED", fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD),
              GRect(0, y + 10, w, 34), GTextAlignmentCenter, COLOR_TEXT);
  }
  y += PBL_IF_ROUND_ELSE(44, 46);
  // A streak of two days or more takes the subtitle.
  const bool streak = s_streak >= 2;
  if (streak) {
    snprintf(s_subtitle_text, sizeof(s_subtitle_text), "%d-DAY STREAK", s_streak);
  } else {
    snprintf(s_subtitle_text, sizeof(s_subtitle_text), "%s",
             s_result.completed ? "WORKOUT COMPLETE" : "ENDED EARLY");
  }
  draw_text(ctx, s_subtitle_text, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
            GRect(0, y, w, 18), GTextAlignmentCenter, streak ? COLOR_GOLD : COLOR_MUTED);
  y += PBL_IF_ROUND_ELSE(19, 21);
  graphics_context_set_fill_color(ctx, COLOR_RED);
  graphics_fill_rect(ctx, GRect(cx - 12, y, 24, 2), 0, GCornerNone);

  // The round screen narrows toward the bottom, so its grid is tighter.
  const int col = large ? 50 : PBL_IF_ROUND_ELSE(32, 34);
  const int row = large ? 54 : PBL_IF_ROUND_ELSE(40, 44);
  y += large ? 8 : 2;
  draw_stat(ctx, GPoint(cx - col, y), s_rounds_text, "ROUNDS", large);
  if (s_result.hr_samples > 0) {
    // With heart rate, it takes the bottom row and punches move up.
    draw_stat(ctx, GPoint(cx + col, y), s_punches_text, "PUNCHES", large);
    draw_stat(ctx, GPoint(cx - col, y + row), s_avg_bpm_text, "AVG BPM", large);
    draw_stat(ctx, GPoint(cx + col, y + row), s_peak_bpm_text, "PEAK BPM", large);
  } else {
    draw_stat(ctx, GPoint(cx + col, y), s_time_text, "TIME", large);
    draw_stat(ctx, GPoint(cx - col, y + row), s_combos_text, "COMBOS", large);
    draw_stat(ctx, GPoint(cx + col, y + row), s_punches_text, "PUNCHES", large);
  }
}

static void select_click(ClickRecognizerRef recognizer, void *context) {
  window_stack_pop(true);
}

static void click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, canvas_update);
  layer_add_child(root, s_canvas);
}

static void window_unload(Window *window) {
  layer_destroy(s_canvas);
  window_destroy(s_window);
  s_window = NULL;
}

void done_window_push(const Session *session, int streak) {
  if (s_window) {
    return;
  }
  s_result = *session;
  s_streak = streak;
  snprintf(s_rounds_text, sizeof(s_rounds_text), "%d/%d", s_result.rounds_completed,
           s_result.settings.rounds);
  format_mmss(s_result.elapsed_secs, s_time_text, sizeof(s_time_text));
  snprintf(s_combos_text, sizeof(s_combos_text), "%d", s_result.combos);
  snprintf(s_punches_text, sizeof(s_punches_text), "%d", s_result.punches);
  snprintf(s_avg_bpm_text, sizeof(s_avg_bpm_text), "%d", session_avg_heart_rate(&s_result));
  snprintf(s_peak_bpm_text, sizeof(s_peak_bpm_text), "%d", s_result.hr_peak);

  s_window = window_create();
  window_set_background_color(s_window, COLOR_BG);
  window_set_click_config_provider(s_window, click_config);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);
}
