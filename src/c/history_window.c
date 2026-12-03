#include "history_window.h"
#include "app.h"
#include "draw.h"
#include "theme.h"

#if HAS_HISTORY_SCREEN

static const char *const WEEKDAY_LETTERS[] = { "S", "M", "T", "W", "T", "F", "S" };

static Window *s_window;
static Layer *s_canvas;

static char s_streak_text[20];
static char s_totals_text[40];

static void draw_bars(GContext *ctx, GRect area, const HistoryDay week[HISTORY_DAYS], int today,
                      bool large) {
  int most = 1;
  for (int i = 0; i < HISTORY_DAYS; i++) {
    most = week[i].punches > most ? week[i].punches : most;
  }

  const int column = area.size.w / HISTORY_DAYS;
  const int bar_w = column - (large ? 8 : 6);
  const int label_h = large ? 20 : 16;
  const int max_h = area.size.h - label_h - 2;
  for (int i = 0; i < HISTORY_DAYS; i++) {
    const int x = area.origin.x + i * column + (column - bar_w) / 2;
    const int bottom = area.origin.y + max_h;
    if (week[i].punches > 0) {
      int h = week[i].punches * max_h / most;
      h = h < 3 ? 3 : h;
      // Training days are red; days with only a false start stay dim.
      graphics_context_set_fill_color(ctx, week[i].workouts ? COLOR_RED : COLOR_MUTED);
      graphics_fill_rect(ctx, GRect(x, bottom - h, bar_w, h), 2, GCornersTop);
    } else {
      graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(COLOR_DIM, COLOR_TEXT));
      graphics_fill_rect(ctx, GRect(x, bottom - 1, bar_w, 1), 0, GCornerNone);
    }

    const bool is_today = week[i].day == today;
    draw_text(ctx, WEEKDAY_LETTERS[history_weekday(week[i].day)],
              fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD),
              GRect(area.origin.x + i * column, bottom + (large ? 0 : -1), column, label_h + 4),
              GTextAlignmentCenter, is_today ? COLOR_GOLD : COLOR_MUTED);
  }
}

static void canvas_update(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const bool large = theme_is_large(bounds);
  const int w = bounds.size.w;
  const int today = app_today();

  graphics_context_set_fill_color(ctx, COLOR_BG);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  HistoryDay week[HISTORY_DAYS];
  history_week(app_history(), today, week);
  int workouts = 0;
  int punches = 0;
  for (int i = 0; i < HISTORY_DAYS; i++) {
    workouts += week[i].workouts;
    punches += week[i].punches;
  }

  int y = PBL_IF_ROUND_ELSE(16, 4) + (large ? 8 : 0);
  draw_text(ctx, "THIS WEEK", fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD
                                                          : FONT_KEY_GOTHIC_14_BOLD),
            GRect(0, y, w, 20), GTextAlignmentCenter, COLOR_MUTED);
  y += large ? 18 : 14;

  const int streak = history_streak(app_history(), today);
  if (streak > 0) {
    snprintf(s_streak_text, sizeof(s_streak_text), "%d-DAY STREAK", streak);
  } else {
    snprintf(s_streak_text, sizeof(s_streak_text), "NO STREAK YET");
  }
  draw_text(ctx, s_streak_text, fonts_get_system_font(large ? FONT_KEY_GOTHIC_28_BOLD
                                                            : FONT_KEY_GOTHIC_24_BOLD),
            GRect(0, y, w, 30), GTextAlignmentCenter, streak > 0 ? COLOR_GOLD : COLOR_TEXT);
  y += large ? 40 : 34;

  const int inset = PBL_IF_ROUND_ELSE(22, 8);
  const int bars_h = bounds.size.h - y - (large ? 44 : 34) - PBL_IF_ROUND_ELSE(14, 0);
  draw_bars(ctx, GRect(inset, y, w - 2 * inset, bars_h), week, today, large);
  y += bars_h + (large ? 10 : 6);

  snprintf(s_totals_text, sizeof(s_totals_text), "%d %s \xc2\xb7 %d %s", workouts,
           workouts == 1 ? "workout" : "workouts", punches, punches == 1 ? "punch" : "punches");
  draw_text(ctx, s_totals_text, fonts_get_system_font(large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
            GRect(0, y, w, 20), GTextAlignmentCenter, COLOR_MUTED);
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

void history_window_push(void) {
  if (s_window) {
    return;
  }
  s_window = window_create();
  window_set_background_color(s_window, COLOR_BG);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);
}

#endif
