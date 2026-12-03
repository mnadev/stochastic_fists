#include "workout_window.h"
#include "app.h"
#include "combos.h"
#include "done_window.h"
#include "draw.h"
#include "session.h"
#include "theme.h"

#define FIRST_CALL_DELAY_MS   2000  // after the bell: time to get the hands up
#define RESUME_CALL_DELAY_MS  1500
#define AFTER_SIGNAL_MS       500   // quiet between a bell or clapper and the next call
#define CALL_RETRY_MS         1000  // a call didn't fit before the next signal
#define SWALLOW_SELECT_MS     400   // after the window opens
#define SWALLOW_SKIP_MS       1000  // after skipping a rest, so a double press doesn't pause

static Window *s_window;
static Layer *s_canvas;

static Session s_session;
static bool s_paused;
static bool s_swallow_select;  // ignore stray SELECT presses for a moment
static AppTimer *s_swallow_timer;

static AppTimer *s_tick_timer;  // one-second session clock
static AppTimer *s_call_timer;  // calls the next combo
static AppTimer *s_step_timer;  // lights up the next move of the combo being called

static const BoxingCombo *s_combo;  // the combo on screen; NULL at the start of a round
static ComboCall s_call;
static int s_active_move;           // whose buzzes are playing; num_moves once the call is over
static uint64_t s_signal_end_ms;    // when the last bell or clapper stops buzzing
static bool s_heart_rate;           // the watch can read heart rate
static int s_bpm;                   // the latest reading, 0 for none

// Text drawing does not copy, so dynamic strings must persist.
static char s_header_text[16];
static char s_clock_text[8];
static char s_next_text[16];
#if defined(PBL_HEALTH)
static char s_bpm_text[12];
#endif

static void cancel_timer(AppTimer **timer) {
  if (*timer) {
    app_timer_cancel(*timer);
    *timer = NULL;
  }
}

static void cancel_all_timers(void) {
  cancel_timer(&s_tick_timer);
  cancel_timer(&s_call_timer);
  cancel_timer(&s_step_timer);
}

static uint64_t now_ms(void) {
  time_t seconds;
  uint16_t ms;
  time_ms(&seconds, &ms);
  return (uint64_t)seconds * 1000 + ms;
}

// Signals cut off anything still buzzing so they are always felt.
static void play_signal(const VibePattern *pattern) {
  vibes_cancel();
  vibes_enqueue_custom_pattern(*pattern);
  uint32_t total_ms = 0;
  for (uint32_t i = 0; i < pattern->num_segments; i++) {
    total_ms += pattern->durations[i];
  }
  s_signal_end_ms = now_ms() + total_ms;
}

static bool calling(void) {
  return s_combo && s_active_move < s_combo->num_moves;
}

// --- Calling combos ---

static void call_cb(void *data);
static void step_cb(void *data);

static void schedule_step(void) {
  const int next = s_active_move + 1;
  const uint32_t at = next < s_combo->num_moves ? s_call.move_start_ms[next] : s_call.total_ms;
  s_step_timer = app_timer_register(at - s_call.move_start_ms[s_active_move], step_cb, NULL);
}

static void step_cb(void *data) {
  s_step_timer = NULL;
  s_active_move++;
  if (s_active_move < s_combo->num_moves) {
    schedule_step();
  } else {
    // The whole combo has been called: the fighter throws it, then resets.
    session_record_call(&s_session, s_combo);
    s_call_timer = app_timer_register(
        combo_throw_time_ms(s_combo, s_session.settings.level, rand()), call_cb, NULL);
  }
  layer_mark_dirty(s_canvas);
}

static void call_cb(void *data) {
  s_call_timer = NULL;
  if (session_in_burnout(&s_session)) {
    return;  // no more calls: nonstop punches until the bell
  }
  // The watch drops a vibration started while another plays, so wait out
  // any bell or clapper first.
  const uint64_t now = now_ms();
  if (now < s_signal_end_ms + AFTER_SIGNAL_MS) {
    s_call_timer = app_timer_register(s_signal_end_ms + AFTER_SIGNAL_MS - now, call_cb, NULL);
    return;
  }

  const BoxingCombo *combo = combos_get_random(s_combo, s_session.settings.level);
  combo_call_build(combo, &s_call);
  if (!session_can_call(&s_session, s_call.total_ms)) {
    s_call_timer = app_timer_register(CALL_RETRY_MS, call_cb, NULL);
    return;
  }

  s_combo = combo;
  s_active_move = 0;
  vibes_enqueue_custom_pattern(combo_call_pattern(&s_call));
  schedule_step();
  layer_mark_dirty(s_canvas);
}

static void stop_calls(void) {
  cancel_timer(&s_call_timer);
  cancel_timer(&s_step_timer);
  s_combo = NULL;
  s_active_move = 0;
}

// --- Session flow ---

static void finish_workout(void) {
  cancel_all_timers();
  s_combo = NULL;  // nothing left to call; let the final bell ring out
  const int streak = app_record_workout(&s_session);
  done_window_push(&s_session, streak);
  window_stack_remove(s_window, false);
}

static void handle_events(uint8_t events) {
  if (events & SESSION_EVENT_WARNING) {
    play_signal(&VP_FLUTTER);
    if (session_in_burnout(&s_session)) {
      stop_calls();  // the clapper starts the burnout
    } else if (calling()) {
      // The clapper cut this call off; drop it and call a fresh one after.
      cancel_timer(&s_step_timer);
      s_combo = NULL;
      s_call_timer = app_timer_register(RESUME_CALL_DELAY_MS, call_cb, NULL);
    }
  }
  if (events & SESSION_EVENT_BELL) {
    play_signal(&VP_BELL);
  }
  if (events & SESSION_EVENT_DONE) {
    finish_workout();
    return;
  }
  if (events & SESSION_EVENT_PHASE) {
    stop_calls();
    light_enable_interaction();
    if (s_session.phase == PHASE_ROUND) {
      s_call_timer = app_timer_register(FIRST_CALL_DELAY_MS, call_cb, NULL);
    }
  }
  layer_mark_dirty(s_canvas);
}

static void read_heart_rate(void) {
#if defined(PBL_HEALTH)
  if (s_heart_rate) {
    s_bpm = health_service_peek_current_value(HealthMetricHeartRateBPM);
    session_record_heart_rate(&s_session, s_bpm);
  }
#endif
}

static void tick_cb(void *data) {
  s_tick_timer = app_timer_register(1000, tick_cb, NULL);
  read_heart_rate();
  handle_events(session_tick(&s_session));
}

static void set_paused(bool paused) {
  s_paused = paused;
  if (paused) {
    cancel_all_timers();
    if (calling()) {
      vibes_cancel();  // drop the half-called combo
      s_combo = NULL;
    }
  } else {
    s_tick_timer = app_timer_register(1000, tick_cb, NULL);
    if (s_session.phase == PHASE_ROUND && !session_in_burnout(&s_session)) {
      s_call_timer = app_timer_register(RESUME_CALL_DELAY_MS, call_cb, NULL);
    }
  }
  layer_mark_dirty(s_canvas);
}

// --- Buttons ---

static void clear_swallow_select_cb(void *data) {
  s_swallow_timer = NULL;
  s_swallow_select = false;
}

static void swallow_select_for(uint32_t ms) {
  s_swallow_select = true;
  cancel_timer(&s_swallow_timer);
  s_swallow_timer = app_timer_register(ms, clear_swallow_select_cb, NULL);
}

static void select_click(ClickRecognizerRef recognizer, void *context) {
  if (s_swallow_select) {
    return;
  }
  if (s_session.phase == PHASE_REST && !s_paused) {
    handle_events(session_skip_rest(&s_session));
    swallow_select_for(SWALLOW_SKIP_MS);
  } else {
    set_paused(!s_paused);
  }
}

// BACK pauses first, so a stray press mid-round never throws a workout away.
static void back_click(ClickRecognizerRef recognizer, void *context) {
  if (s_session.phase == PHASE_COUNTDOWN) {
    window_stack_pop(true);  // nothing has happened yet
  } else if (s_paused) {
    handle_events(session_end(&s_session));
  } else {
    set_paused(true);
  }
}

static void click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_single_click_subscribe(BUTTON_ID_BACK, back_click);
}

// --- Drawing ---

static GFont font(const char *key) {
  return fonts_get_system_font(key);
}

static void draw_track(GContext *ctx, GRect bounds, int thickness, bool rest) {
  const bool final_seconds = s_session.phase != PHASE_COUNTDOWN &&
                             s_session.remaining <= SESSION_WARNING_SECS;
  GColor track = rest ? COLOR_REST_TRACK : COLOR_DIM;
  GColor fill = rest ? COLOR_REST_TEXT : COLOR_RED;
  if (final_seconds) {
    fill = rest ? COLOR_REST_ACCENT : COLOR_GOLD;
  }
  draw_progress(ctx, bounds, s_session.remaining, session_phase_secs(&s_session), thickness,
                track, fill);
}

// Top of a block `height` pixels tall, centered in the space under the clock.
static int centered_top(GRect body, int height) {
  return body.origin.y + (body.size.h - height) / 2;
}

// The combo as a row of dice; the die being buzzed lights up.
static void draw_combo(GContext *ctx, GRect body, bool large) {
  const int n = s_combo->num_moves;
  const int gap = large ? 7 : 4;
  int tile = large ? 39 : PBL_IF_ROUND_ELSE(33, 29);
  if (tile * n + gap * (n - 1) > body.size.w) {
    tile = ((body.size.w - gap * (n - 1)) / n) | 1;
  }
  const int row_w = tile * n + gap * (n - 1);
  int x = body.origin.x + (body.size.w - row_w) / 2;
  const int y = centered_top(body, tile + (large ? 30 : 24));
  for (int m = 0; m < n; m++, x += tile + gap) {
    TileState state = m < s_active_move ? TILE_CALLED
                    : m == s_active_move ? TILE_ACTIVE : TILE_IDLE;
    draw_move_tile(ctx, GRect(x, y, tile, tile), s_combo->moves[m], state);
  }

  // Under the dice: the move being buzzed, or the whole combo once it has been called.
  GRect line = GRect(body.origin.x, y + tile + (large ? 6 : 3), body.size.w, large ? 28 : 24);
  if (calling()) {
    const uint8_t move = s_combo->moves[s_active_move];
    draw_text(ctx, move_short_name(move), font(large ? FONT_KEY_GOTHIC_24_BOLD
                                                     : FONT_KEY_GOTHIC_18_BOLD),
              line, GTextAlignmentCenter, move_is_punch(move) ? COLOR_RED : COLOR_GOLD);
  } else {
    static char s_names[40];
    s_names[0] = '\0';
    for (int m = 0; m < n; m++) {
      strncat(s_names, m ? " " : "", sizeof(s_names) - strlen(s_names) - 1);
      strncat(s_names, move_short_name(s_combo->moves[m]), sizeof(s_names) - strlen(s_names) - 1);
    }
    GFont names_font = font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
    GSize size = graphics_text_layout_get_content_size(s_names, names_font, line,
                                                       GTextOverflowModeWordWrap,
                                                       GTextAlignmentCenter);
    if (size.h <= (large ? 22 : 18)) {  // only when it fits on one line
      draw_text(ctx, s_names, names_font, GRect(line.origin.x, line.origin.y + 3, line.size.w, 20),
                GTextAlignmentCenter, COLOR_MUTED);
    }
  }
}

static void draw_paused(GContext *ctx, GRect body, bool large, bool rest) {
  const GColor accent = rest ? COLOR_REST_ACCENT : COLOR_GOLD;
  const GColor muted = rest ? COLOR_REST_MUTED : COLOR_MUTED;
  const int cx = body.origin.x + body.size.w / 2;
  const int bar_h = large ? 22 : 16;
  const int top = centered_top(body, bar_h + (large ? 30 : 26) + 33);
  graphics_context_set_fill_color(ctx, accent);
  graphics_fill_rect(ctx, GRect(cx - 9, top, 6, bar_h), 1, GCornersAll);
  graphics_fill_rect(ctx, GRect(cx + 3, top, 6, bar_h), 1, GCornersAll);

  int y = top + bar_h - 2;
  draw_text(ctx, "PAUSED", font(FONT_KEY_GOTHIC_24_BOLD), GRect(body.origin.x, y, body.size.w, 28),
            GTextAlignmentCenter, accent);
  y += large ? 30 : 26;
  draw_text(ctx, "SELECT to resume", font(FONT_KEY_GOTHIC_14_BOLD),
            GRect(body.origin.x, y, body.size.w, 18), GTextAlignmentCenter, muted);
  draw_text(ctx, "BACK to end", font(FONT_KEY_GOTHIC_14_BOLD),
            GRect(body.origin.x, y + 15, body.size.w, 18), GTextAlignmentCenter, muted);
}

// Font boxes start a few pixels above the glyphs, so text blocks are nudged up
// to look centered.
static void draw_round_start(GContext *ctx, GRect body) {
  draw_text(ctx, "FIGHT!", font(FONT_KEY_BITHAM_30_BLACK),
            GRect(body.origin.x, centered_top(body, 30) - 8, body.size.w, 40),
            GTextAlignmentCenter, COLOR_RED);
}

// The last 10 seconds of the last round: no calls, nonstop punches.
static void draw_burnout(GContext *ctx, GRect body, bool large) {
  const int top = centered_top(body, large ? 52 : 44) - 6;
  draw_text(ctx, "BURNOUT!", font(large ? FONT_KEY_BITHAM_30_BLACK : FONT_KEY_GOTHIC_28_BOLD),
            GRect(body.origin.x, top, body.size.w, 36), GTextAlignmentCenter, COLOR_RED);
  draw_text(ctx, "PUNCH NONSTOP", font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD),
            GRect(body.origin.x, top + (large ? 36 : 30), body.size.w, 20), GTextAlignmentCenter,
            COLOR_GOLD);
}

static void draw_get_ready(GContext *ctx, GRect body, bool large) {
  const bool quiet = quiet_time_is_active();
  const int top = centered_top(body, quiet ? 46 : 24) - 6;
  draw_text(ctx, "GET READY", font(large ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD),
            GRect(body.origin.x, top, body.size.w, 30), GTextAlignmentCenter, COLOR_GOLD);
  if (quiet) {
    draw_text(ctx, "QUIET TIME: NO BUZZES", font(FONT_KEY_GOTHIC_14_BOLD),
              GRect(body.origin.x, top + (large ? 34 : 28), body.size.w, 18),
              GTextAlignmentCenter, COLOR_RED);
  }
}

static void draw_next_round(GContext *ctx, GRect body, bool large) {
  const bool show_bpm = s_bpm > 0;
  int y = centered_top(body, (large ? 58 : 48) + (show_bpm ? 22 : 0)) - 4;
  draw_text(ctx, "UP NEXT", font(FONT_KEY_GOTHIC_14_BOLD), GRect(body.origin.x, y, body.size.w, 18),
            GTextAlignmentCenter, COLOR_REST_MUTED);
  y += large ? 14 : 10;
  snprintf(s_next_text, sizeof(s_next_text), "ROUND %d", s_session.round);
  draw_text(ctx, s_next_text, font(large ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_24_BOLD),
            GRect(body.origin.x, y, body.size.w, 30), GTextAlignmentCenter, COLOR_REST_TEXT);
  y += large ? 40 : 34;
  draw_round_dots(ctx, GPoint(body.origin.x + body.size.w / 2, y), s_session.settings.rounds,
                  s_session.round, COLOR_REST_TEXT, COLOR_REST_ACCENT, COLOR_REST_MUTED);
#if defined(PBL_HEALTH)
  if (show_bpm) {
    snprintf(s_bpm_text, sizeof(s_bpm_text), "%d BPM", s_bpm);
    draw_heart_rate(ctx, GPoint(body.origin.x + body.size.w / 2, y + (large ? 22 : 18)), s_bpm_text,
                    large, COLOR_REST_TEXT, COLOR_REST_ACCENT);
  }
#endif
}

static void canvas_update(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const bool large = theme_is_large(bounds);
  const bool rest = s_session.phase == PHASE_REST;
  const int track = large ? 6 : PBL_IF_ROUND_ELSE(6, 4);
  const int w = bounds.size.w;

  graphics_context_set_fill_color(ctx, rest ? COLOR_REST_BG : COLOR_BG);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  draw_track(ctx, bounds, track, rest);

  const GColor text = rest ? COLOR_REST_TEXT : COLOR_TEXT;
  const GColor muted = rest ? COLOR_REST_MUTED : COLOR_MUTED;

  // Header: which round, or that this is the rest. Mid-round, Quiet Time
  // silences every call, so that takes the header.
  int y = PBL_IF_ROUND_ELSE(17, 7) + (large ? 6 : 0);
  GColor header_color = muted;
  if (rest) {
    snprintf(s_header_text, sizeof(s_header_text), "REST");
  } else if (s_session.phase == PHASE_ROUND && quiet_time_is_active()) {
    snprintf(s_header_text, sizeof(s_header_text), "QUIET TIME ON");
    header_color = COLOR_GOLD;
  } else {
    snprintf(s_header_text, sizeof(s_header_text), "ROUND %d/%d", s_session.round,
             s_session.settings.rounds);
  }
  draw_text(ctx, s_header_text, font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
            GRect(0, y, w, 28), GTextAlignmentCenter, header_color);
  y += large ? 26 : 20;

  // The clock, or the 3-2-1 before the first bell.
  if (s_session.phase == PHASE_COUNTDOWN) {
    snprintf(s_clock_text, sizeof(s_clock_text), "%d", s_session.remaining);
    draw_text(ctx, s_clock_text, font(FONT_KEY_ROBOTO_BOLD_SUBSET_49), GRect(0, y - 6, w, 56),
              GTextAlignmentCenter, text);
  } else {
    format_mmss(s_session.remaining, s_clock_text, sizeof(s_clock_text));
    draw_text(ctx, s_clock_text, font(FONT_KEY_LECO_42_NUMBERS), GRect(0, y, w, 50),
              GTextAlignmentCenter, text);
  }
  y += large ? 60 : 52;

  const int side = track + PBL_IF_ROUND_ELSE(14, 7);
  const GRect body = GRect(side, y, w - 2 * side, bounds.size.h - y - track - 2);
  if (s_paused) {
    draw_paused(ctx, body, large, rest);
  } else if (s_session.phase == PHASE_COUNTDOWN) {
    draw_get_ready(ctx, body, large);
  } else if (rest) {
    draw_next_round(ctx, body, large);
  } else if (session_in_burnout(&s_session)) {
    draw_burnout(ctx, body, large);
  } else if (s_combo) {
    draw_combo(ctx, body, large);
  } else {
    draw_round_start(ctx, body);
  }
}

// --- Window ---

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, canvas_update);
  layer_add_child(root, s_canvas);
}

static void window_appear(Window *window) {
  // The press that opened this window can leak through as a SELECT; ignore
  // selects briefly so the workout does not start paused.
  swallow_select_for(SWALLOW_SELECT_MS);
}

static void window_unload(Window *window) {
  cancel_all_timers();
  cancel_timer(&s_swallow_timer);
#if defined(PBL_HEALTH)
  if (s_heart_rate) {
    health_service_set_heart_rate_sample_period(0);  // back to the battery-friendly default
  }
#endif
  if (calling()) {
    vibes_cancel();
  }
  layer_destroy(s_canvas);
  window_destroy(s_window);
  s_window = NULL;
}

void workout_window_push(const WorkoutSettings *settings) {
  if (s_window) {
    return;  // already running (a double press)
  }
  session_start(&s_session, settings);
  s_paused = false;
  s_combo = NULL;
  s_active_move = 0;
  s_bpm = 0;
  s_heart_rate = false;
#if defined(PBL_HEALTH)
  // Watches with a heart rate sensor read it every second during the workout.
  const time_t now = time(NULL);
  s_heart_rate = health_service_metric_accessible(HealthMetricHeartRateBPM, now, now) &
                 HealthServiceAccessibilityMaskAvailable;
  if (s_heart_rate) {
    health_service_set_heart_rate_sample_period(1);
  }
#endif

  s_window = window_create();
  window_set_background_color(s_window, COLOR_BG);
  window_set_click_config_provider(s_window, click_config);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .appear = window_appear,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);
  s_tick_timer = app_timer_register(1000, tick_cb, NULL);
}
