// Host-side tests for the watch app's pure logic: how combos are called as
// vibrations, how settings persist, and how a workout session advances.
// Run with test/run.sh.
#include <pebble.h>
#include "combos.h"
#include "session.h"
#include "settings.h"

void fake_persist_reset(void);

static int s_checks;
static int s_failures;

static void check(bool ok, const char *expr, const char *file, int line) {
  s_checks++;
  if (!ok) {
    s_failures++;
    printf("FAIL %s:%d: %s\n", file, line, expr);
  }
}

static void check_long(long actual, long expected, const char *expr, const char *file, int line) {
  s_checks++;
  if (actual != expected) {
    s_failures++;
    printf("FAIL %s:%d: %s was %ld, expected %ld\n", file, line, expr, actual, expected);
  }
}

static void check_str(const char *actual, const char *expected, const char *expr,
                      const char *file, int line) {
  s_checks++;
  if (strcmp(actual, expected) != 0) {
    s_failures++;
    printf("FAIL %s:%d: %s was \"%s\", expected \"%s\"\n", file, line, expr, actual, expected);
  }
}

static void check_durations(const ComboCall *call, const uint32_t *want, uint32_t num,
                            const char *file, int line) {
  check_long(call->num_segments, num, "call.num_segments", file, line);
  uint32_t n = call->num_segments < num ? call->num_segments : num;
  for (uint32_t i = 0; i < n; i++) {
    if (call->durations[i] != want[i]) {
      char expr[32];
      snprintf(expr, sizeof(expr), "call.durations[%u]", (unsigned)i);
      check_long(call->durations[i], want[i], expr, file, line);
      return;
    }
  }
}

#define CHECK(cond) check((cond), #cond, __FILE__, __LINE__)
#define CHECK_EQ(actual, expected) \
  check_long((long)(actual), (long)(expected), #actual, __FILE__, __LINE__)
#define CHECK_STR(actual, expected) check_str((actual), (expected), #actual, __FILE__, __LINE__)
#define CHECK_DURATIONS(call, want) \
  check_durations((call), (want), ARRAY_LENGTH(want), __FILE__, __LINE__)

// --- Combo calls ---

static void test_each_punch_is_that_many_taps(void) {
  for (uint8_t punch = MOVE_JAB; punch <= MOVE_REAR_UPPERCUT; punch++) {
    BoxingCombo combo = { .moves = { punch }, .num_moves = 1 };
    ComboCall call;
    combo_call_build(&combo, &call);
    int taps = 0;
    for (uint32_t i = 0; i < call.num_segments; i += 2) {
      CHECK_EQ(call.durations[i], TAP_ON_MS);
      taps++;
    }
    for (uint32_t i = 1; i < call.num_segments; i += 2) {
      CHECK_EQ(call.durations[i], TAP_OFF_MS);
    }
    CHECK_EQ(taps, punch);
  }
}

static void test_three_is_three_taps(void) {
  BoxingCombo combo = { .moves = { MOVE_LEAD_HOOK }, .num_moves = 1 };
  ComboCall call;
  combo_call_build(&combo, &call);
  const uint32_t want[] = { TAP_ON_MS, TAP_OFF_MS, TAP_ON_MS, TAP_OFF_MS, TAP_ON_MS };
  CHECK_DURATIONS(&call, want);
  CHECK_EQ(call.total_ms, 3 * TAP_ON_MS + 2 * TAP_OFF_MS);
}

static void test_moves_are_split_by_a_long_gap(void) {
  BoxingCombo combo = { .moves = { MOVE_JAB, MOVE_CROSS }, .num_moves = 2 };
  ComboCall call;
  combo_call_build(&combo, &call);
  const uint32_t want[] = { TAP_ON_MS, MOVE_GAP_MS, TAP_ON_MS, TAP_OFF_MS, TAP_ON_MS };
  CHECK_DURATIONS(&call, want);
  CHECK_EQ(call.move_start_ms[0], 0);
  CHECK_EQ(call.move_start_ms[1], TAP_ON_MS + MOVE_GAP_MS);
  CHECK_EQ(call.total_ms, 3 * TAP_ON_MS + TAP_OFF_MS + MOVE_GAP_MS);
}

static void test_slip_is_one_long_buzz(void) {
  BoxingCombo combo = { .moves = { MOVE_SLIP }, .num_moves = 1 };
  ComboCall call;
  combo_call_build(&combo, &call);
  const uint32_t want[] = { LONG_ON_MS };
  CHECK_DURATIONS(&call, want);
}

static void test_roll_is_two_long_buzzes(void) {
  BoxingCombo combo = { .moves = { MOVE_ROLL }, .num_moves = 1 };
  ComboCall call;
  combo_call_build(&combo, &call);
  const uint32_t want[] = { LONG_ON_MS, LONG_OFF_MS, LONG_ON_MS };
  CHECK_DURATIONS(&call, want);
}

static void test_roll_three_two_lines_up_each_move(void) {
  BoxingCombo combo = { .moves = { MOVE_ROLL, MOVE_LEAD_HOOK, MOVE_CROSS }, .num_moves = 3 };
  ComboCall call;
  combo_call_build(&combo, &call);
  const uint32_t want[] = {
    LONG_ON_MS, LONG_OFF_MS, LONG_ON_MS, MOVE_GAP_MS,
    TAP_ON_MS, TAP_OFF_MS, TAP_ON_MS, TAP_OFF_MS, TAP_ON_MS, MOVE_GAP_MS,
    TAP_ON_MS, TAP_OFF_MS, TAP_ON_MS,
  };
  CHECK_DURATIONS(&call, want);
  const uint32_t hook_start = 2 * LONG_ON_MS + LONG_OFF_MS + MOVE_GAP_MS;
  const uint32_t cross_start = hook_start + 3 * TAP_ON_MS + 2 * TAP_OFF_MS + MOVE_GAP_MS;
  CHECK_EQ(call.move_start_ms[0], 0);
  CHECK_EQ(call.move_start_ms[1], hook_start);
  CHECK_EQ(call.move_start_ms[2], cross_start);
  CHECK_EQ(call.total_ms, cross_start + 2 * TAP_ON_MS + TAP_OFF_MS);
}

static void test_longest_call_fits_the_buffer(void) {
  BoxingCombo combo = {
    .moves = { MOVE_REAR_UPPERCUT, MOVE_REAR_UPPERCUT, MOVE_REAR_UPPERCUT, MOVE_REAR_UPPERCUT },
    .num_moves = 4,
  };
  ComboCall call;
  combo_call_build(&combo, &call);
  CHECK_EQ(call.num_segments, 4 * 11 + 3);
  CHECK(call.num_segments > 0 && call.num_segments <= MAX_CALL_SEGMENTS);
  if (call.num_segments > 0) {
    CHECK_EQ(call.durations[call.num_segments - 1], TAP_ON_MS);  // ends on a tap, not a gap
  }
  CHECK_EQ(call.total_ms, 4 * (6 * TAP_ON_MS + 5 * TAP_OFF_MS) + 3 * MOVE_GAP_MS);
}

// The vocabulary only works if each kind of buzz is easy to tell apart on the wrist.
static void test_signals_are_easy_to_tell_apart(void) {
  CHECK(MOVE_GAP_MS >= 3 * TAP_OFF_MS);           // the end of a number is obvious
  CHECK(LONG_ON_MS >= 4 * TAP_ON_MS);             // a slip never feels like a jab
  CHECK_EQ(VP_BELL.num_segments, 1);
  CHECK(VP_BELL.durations[0] >= 2 * LONG_ON_MS);  // the bell never feels like a slip
  // The flutter is a rattle, too fast to count as taps.
  CHECK(VP_FLUTTER.num_segments >= 9);
  for (uint32_t i = 0; i + 1 < VP_FLUTTER.num_segments; i++) {
    CHECK(VP_FLUTTER.durations[i] + VP_FLUTTER.durations[i + 1] <= (TAP_ON_MS + TAP_OFF_MS) / 2);
  }
}

static void test_combo_table_is_well_formed(void) {
  CHECK(combos_count() > 0);
  for (int i = 0; i < combos_count(); i++) {
    const BoxingCombo *combo = combos_get(i);
    CHECK(combo->num_moves >= 1 && combo->num_moves <= MAX_COMBO_MOVES);
    for (int m = 0; m < combo->num_moves; m++) {
      CHECK(combo->moves[m] >= MOVE_JAB && combo->moves[m] <= MOVE_ROLL);
    }
  }
}

static void test_random_combo_never_repeats_back_to_back(void) {
  srand(7);
  const BoxingCombo *previous = NULL;
  int outside_table = 0;
  int repeats = 0;
  for (int i = 0; i < 500; i++) {
    const BoxingCombo *next = combos_get_random(previous);
    bool in_table = false;
    for (int c = 0; c < combos_count(); c++) {
      in_table = in_table || next == combos_get(c);
    }
    outside_table += !in_table;
    repeats += next == previous;
    previous = next;
  }
  CHECK_EQ(outside_table, 0);
  CHECK_EQ(repeats, 0);
}

static void test_punch_count_ignores_defense(void) {
  BoxingCombo slip_one_two = { .moves = { MOVE_SLIP, MOVE_JAB, MOVE_CROSS }, .num_moves = 3 };
  BoxingCombo one_two_roll_three = {
    .moves = { MOVE_JAB, MOVE_CROSS, MOVE_ROLL, MOVE_LEAD_HOOK }, .num_moves = 4,
  };
  CHECK_EQ(combo_punch_count(&slip_one_two), 2);
  CHECK_EQ(combo_punch_count(&one_two_roll_three), 3);
}

// --- Settings ---

static void test_fresh_install_gets_defaults(void) {
  fake_persist_reset();
  WorkoutSettings s;
  settings_load(&s);
  CHECK_EQ(s.rounds, 3);
  CHECK_EQ(s.round_secs, 180);
  CHECK_EQ(s.rest_secs, 60);
}

// v1 stored rounds as a count (key 1) and the lengths as indexes into
// {1:00, 2:00, 3:00} (key 2) and {30, 60, 90} seconds (key 3).
static void test_v1_settings_carry_over(void) {
  fake_persist_reset();
  persist_write_int(1, 5);
  persist_write_int(2, 0);
  persist_write_int(3, 2);
  WorkoutSettings s;
  settings_load(&s);
  CHECK_EQ(s.rounds, 5);
  CHECK_EQ(s.round_secs, 60);
  CHECK_EQ(s.rest_secs, 90);
}

static void test_saved_settings_round_trip(void) {
  fake_persist_reset();
  persist_write_int(2, 0);  // a stale v1 value must not win over the new one
  WorkoutSettings saved = { .rounds = 7, .round_secs = 240, .rest_secs = 45 };
  settings_save(&saved);
  WorkoutSettings s;
  settings_load(&s);
  CHECK_EQ(s.rounds, 7);
  CHECK_EQ(s.round_secs, 240);
  CHECK_EQ(s.rest_secs, 45);
}

static void test_corrupt_values_fall_back_to_defaults(void) {
  fake_persist_reset();
  WorkoutSettings bad = { .rounds = 13, .round_secs = 45, .rest_secs = 200 };
  settings_save(&bad);
  WorkoutSettings s;
  settings_load(&s);
  CHECK_EQ(s.rounds, 3);
  CHECK_EQ(s.round_secs, 180);
  CHECK_EQ(s.rest_secs, 60);

  fake_persist_reset();
  persist_write_int(1, 0);
  persist_write_int(2, 7);
  persist_write_int(3, -1);
  settings_load(&s);
  CHECK_EQ(s.rounds, 3);
  CHECK_EQ(s.round_secs, 180);
  CHECK_EQ(s.rest_secs, 60);
}

static void test_step_stops_at_the_ends(void) {
  CHECK_EQ(settings_step(5, 1, ROUNDS_MIN, ROUNDS_MAX), 6);
  CHECK_EQ(settings_step(12, 1, 1, 12), 12);
  CHECK_EQ(settings_step(1, -1, 1, 12), 1);
  CHECK_EQ(settings_step(300, 30, 30, 300), 300);
  CHECK_EQ(settings_step(30, -30, 30, 300), 30);
}

static void test_total_has_no_rest_after_the_last_round(void) {
  WorkoutSettings three = { .rounds = 3, .round_secs = 180, .rest_secs = 60 };
  WorkoutSettings one = { .rounds = 1, .round_secs = 120, .rest_secs = 60 };
  CHECK_EQ(settings_total_secs(&three), 660);
  CHECK_EQ(settings_total_secs(&one), 120);
}

static void test_format_mmss(void) {
  char buf[8];
  format_mmss(660, buf, sizeof(buf));
  CHECK_STR(buf, "11:00");
  format_mmss(65, buf, sizeof(buf));
  CHECK_STR(buf, "1:05");
  format_mmss(0, buf, sizeof(buf));
  CHECK_STR(buf, "0:00");
  format_mmss(-5, buf, sizeof(buf));
  CHECK_STR(buf, "0:00");
}

// --- Session ---

static const WorkoutSettings TWO_SHORT_ROUNDS = { .rounds = 2, .round_secs = 30, .rest_secs = 15 };

// Ticks `count` times and returns every event seen, OR'd together.
static uint8_t tick_n(Session *session, int count) {
  uint8_t events = SESSION_EVENT_NONE;
  for (int i = 0; i < count; i++) {
    events |= session_tick(session);
  }
  return events;
}

static void test_session_counts_down_then_rings_the_bell(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  CHECK_EQ(s.phase, PHASE_COUNTDOWN);
  CHECK_EQ(s.remaining, 3);
  CHECK_EQ(s.round, 1);
  CHECK_EQ(tick_n(&s, 2), SESSION_EVENT_NONE);
  CHECK_EQ(s.remaining, 1);
  CHECK_EQ(session_tick(&s), SESSION_EVENT_BELL | SESSION_EVENT_PHASE);
  CHECK_EQ(s.phase, PHASE_ROUND);
  CHECK_EQ(s.remaining, 30);
  CHECK_EQ(s.elapsed_secs, 0);
}

static void test_warning_fires_once_with_ten_seconds_left(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  tick_n(&s, 3);
  CHECK_EQ(tick_n(&s, 19), SESSION_EVENT_NONE);
  CHECK_EQ(s.remaining, 11);
  CHECK_EQ(session_tick(&s), SESSION_EVENT_WARNING);
  CHECK_EQ(s.remaining, 10);
  CHECK_EQ(tick_n(&s, 9), SESSION_EVENT_NONE);
}

static void test_round_ends_into_rest_then_next_round(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  tick_n(&s, 3 + 29);
  CHECK_EQ(session_tick(&s), SESSION_EVENT_BELL | SESSION_EVENT_PHASE);
  CHECK_EQ(s.phase, PHASE_REST);
  CHECK_EQ(s.remaining, 15);
  CHECK_EQ(s.round, 2);
  CHECK_EQ(s.rounds_completed, 1);
  CHECK_EQ(tick_n(&s, 4), SESSION_EVENT_NONE);
  CHECK_EQ(session_tick(&s), SESSION_EVENT_WARNING);  // 10s left in the rest
  tick_n(&s, 9);
  CHECK_EQ(session_tick(&s), SESSION_EVENT_BELL | SESSION_EVENT_PHASE);
  CHECK_EQ(s.phase, PHASE_ROUND);
  CHECK_EQ(s.round, 2);
  CHECK_EQ(s.remaining, 30);
}

static void test_last_round_finishes_the_workout(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  tick_n(&s, 3 + 30 + 15 + 29);
  CHECK_EQ(session_tick(&s), SESSION_EVENT_BELL | SESSION_EVENT_PHASE | SESSION_EVENT_DONE);
  CHECK_EQ(s.phase, PHASE_DONE);
  CHECK(s.completed);
  CHECK_EQ(s.rounds_completed, 2);
  CHECK_EQ(s.elapsed_secs, 30 + 15 + 30);
  CHECK_EQ(session_tick(&s), SESSION_EVENT_NONE);
}

static void test_single_round_workout_never_rests(void) {
  const WorkoutSettings one = { .rounds = 1, .round_secs = 30, .rest_secs = 60 };
  Session s;
  session_start(&s, &one);
  tick_n(&s, 3 + 29);
  CHECK_EQ(session_tick(&s), SESSION_EVENT_BELL | SESSION_EVENT_PHASE | SESSION_EVENT_DONE);
  CHECK_EQ(s.phase, PHASE_DONE);
}

static void test_skipping_rest_starts_the_next_round(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  tick_n(&s, 3 + 30 + 5);
  CHECK_EQ(s.phase, PHASE_REST);
  CHECK_EQ(session_skip_rest(&s), SESSION_EVENT_BELL | SESSION_EVENT_PHASE);
  CHECK_EQ(s.phase, PHASE_ROUND);
  CHECK_EQ(s.round, 2);
  CHECK_EQ(s.remaining, 30);
  CHECK_EQ(s.elapsed_secs, 35);
}

static void test_skip_rest_does_nothing_mid_round(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  tick_n(&s, 3 + 5);
  CHECK_EQ(session_skip_rest(&s), SESSION_EVENT_NONE);
  CHECK_EQ(s.phase, PHASE_ROUND);
  CHECK_EQ(s.remaining, 25);
}

static void test_ending_early_is_not_a_completion(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  tick_n(&s, 3 + 12);
  CHECK_EQ(session_end(&s), SESSION_EVENT_PHASE | SESSION_EVENT_DONE);
  CHECK_EQ(s.phase, PHASE_DONE);
  CHECK(!s.completed);
  CHECK_EQ(s.rounds_completed, 0);
  CHECK_EQ(s.elapsed_secs, 12);
}

static void test_ending_in_the_countdown_counts_nothing(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  tick_n(&s, 1);
  CHECK_EQ(session_end(&s), SESSION_EVENT_PHASE | SESSION_EVENT_DONE);
  CHECK_EQ(s.phase, PHASE_DONE);
  CHECK_EQ(s.rounds_completed, 0);
  CHECK_EQ(s.elapsed_secs, 0);
}

static void test_ending_in_a_rest_keeps_finished_rounds(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  tick_n(&s, 3 + 30 + 4);
  CHECK_EQ(s.phase, PHASE_REST);
  CHECK_EQ(session_end(&s), SESSION_EVENT_PHASE | SESSION_EVENT_DONE);
  CHECK(!s.completed);
  CHECK_EQ(s.rounds_completed, 1);
  CHECK_EQ(s.elapsed_secs, 34);
  CHECK_EQ(session_end(&s), SESSION_EVENT_NONE);  // ending twice does nothing
}

static void test_phase_secs_follows_the_phase(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  CHECK_EQ(session_phase_secs(&s), 3);
  tick_n(&s, 3);
  CHECK_EQ(session_phase_secs(&s), 30);
  tick_n(&s, 30);
  CHECK_EQ(session_phase_secs(&s), 15);
}

static void test_calls_only_fit_before_the_next_signal(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  CHECK(!session_can_call(&s, 1000));  // still counting down
  tick_n(&s, 3);                        // 30s left: the warning is 20s away
  CHECK(session_can_call(&s, 2000));
  tick_n(&s, 17);                       // 13s left: the warning is 3s away
  CHECK(session_can_call(&s, 3000 - SESSION_CALL_MARGIN_MS));
  CHECK(!session_can_call(&s, 3001 - SESSION_CALL_MARGIN_MS));
  tick_n(&s, 5);                        // 8s left: the bell is next
  CHECK(session_can_call(&s, 2000));
  tick_n(&s, 6);                        // 2s left
  CHECK(!session_can_call(&s, 1500));
  tick_n(&s, 2);
  CHECK_EQ(s.phase, PHASE_REST);
  CHECK(!session_can_call(&s, 100));
}

static void test_recorded_calls_add_up_punches(void) {
  Session s;
  session_start(&s, &TWO_SHORT_ROUNDS);
  BoxingCombo slip_one_two = { .moves = { MOVE_SLIP, MOVE_JAB, MOVE_CROSS }, .num_moves = 3 };
  BoxingCombo three_four = { .moves = { MOVE_LEAD_HOOK, MOVE_REAR_HOOK }, .num_moves = 2 };
  session_record_call(&s, &slip_one_two);
  session_record_call(&s, &three_four);
  CHECK_EQ(s.combos, 2);
  CHECK_EQ(s.punches, 4);
}

int main(void) {
  test_each_punch_is_that_many_taps();
  test_three_is_three_taps();
  test_moves_are_split_by_a_long_gap();
  test_slip_is_one_long_buzz();
  test_roll_is_two_long_buzzes();
  test_roll_three_two_lines_up_each_move();
  test_longest_call_fits_the_buffer();
  test_signals_are_easy_to_tell_apart();
  test_combo_table_is_well_formed();
  test_random_combo_never_repeats_back_to_back();
  test_punch_count_ignores_defense();

  test_fresh_install_gets_defaults();
  test_v1_settings_carry_over();
  test_saved_settings_round_trip();
  test_corrupt_values_fall_back_to_defaults();
  test_step_stops_at_the_ends();
  test_total_has_no_rest_after_the_last_round();
  test_format_mmss();

  test_session_counts_down_then_rings_the_bell();
  test_warning_fires_once_with_ten_seconds_left();
  test_round_ends_into_rest_then_next_round();
  test_last_round_finishes_the_workout();
  test_single_round_workout_never_rests();
  test_skipping_rest_starts_the_next_round();
  test_skip_rest_does_nothing_mid_round();
  test_ending_early_is_not_a_completion();
  test_ending_in_the_countdown_counts_nothing();
  test_ending_in_a_rest_keeps_finished_rounds();
  test_phase_secs_follows_the_phase();
  test_calls_only_fit_before_the_next_signal();
  test_recorded_calls_add_up_punches();

  printf("%d checks, %d failures\n", s_checks, s_failures);
  return s_failures == 0 ? 0 : 1;
}
