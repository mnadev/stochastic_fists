// Host-side tests for the watch app's pure logic: how combos are called as
// vibrations, how settings persist, how a workout session advances, the
// workout history and streak, and when the daily reminder fires.
// Run with test/run.sh, which sets local time to UTC.
#include <pebble.h>
#include "combos.h"
#include "history.h"
#include "reminder.h"
#include "session.h"
#include "settings.h"

void fake_persist_reset(void);
void fake_wakeup_reset(void);
void fake_wakeup_block(time_t timestamp);
int fake_wakeup_count(void);
time_t fake_wakeup_time(int index);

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
  for (int level = LEVEL_BEGINNER; level < LEVEL_COUNT; level++) {
    const BoxingCombo *previous = NULL;
    int outside_table = 0;
    int too_hard = 0;
    int repeats = 0;
    for (int i = 0; i < 300; i++) {
      const BoxingCombo *next = combos_get_random(previous, level);
      bool in_table = false;
      for (int c = 0; c < combos_count(); c++) {
        in_table = in_table || next == combos_get(c);
      }
      outside_table += !in_table;
      too_hard += in_table && next->level > level;
      repeats += next == previous;
      previous = next;
    }
    CHECK_EQ(outside_table, 0);
    CHECK_EQ(too_hard, 0);
    CHECK_EQ(repeats, 0);
  }
}

// --- Levels ---

// Punches 1-4 only, in combos of at most three.
static bool is_basic(const BoxingCombo *combo) {
  if (combo->num_moves > 3) {
    return false;
  }
  for (int m = 0; m < combo->num_moves; m++) {
    if (combo->moves[m] < MOVE_JAB || combo->moves[m] > MOVE_REAR_HOOK) {
      return false;
    }
  }
  return true;
}

static void test_beginner_only_gets_short_combos_of_punches_1_to_4(void) {
  srand(11);
  const BoxingCombo *combo = NULL;
  int not_basic = 0;
  for (int i = 0; i < 500; i++) {
    combo = combos_get_random(combo, LEVEL_BEGINNER);
    not_basic += !is_basic(combo);
  }
  CHECK_EQ(not_basic, 0);
}

static void test_fighter_adds_uppercuts_and_defense_but_no_pro_combos(void) {
  srand(12);
  const BoxingCombo *combo = NULL;
  int advanced = 0;
  int pro = 0;
  for (int i = 0; i < 500; i++) {
    combo = combos_get_random(combo, LEVEL_FIGHTER);
    advanced += !is_basic(combo);
    pro += combo->level == LEVEL_PRO;
  }
  CHECK(advanced > 0);
  CHECK_EQ(pro, 0);
}

static void test_pro_calls_pro_only_combos(void) {
  srand(13);
  const BoxingCombo *combo = NULL;
  int pro = 0;
  for (int i = 0; i < 500; i++) {
    combo = combos_get_random(combo, LEVEL_PRO);
    pro += combo->level == LEVEL_PRO;
  }
  CHECK(pro > 0);
}

static void test_longer_combos_get_more_time_to_throw(void) {
  const BoxingCombo one_two = { .moves = { 1, 2 }, .num_moves = 2 };
  const BoxingCombo four = { .moves = { 1, 2, 3, 2 }, .num_moves = 4 };
  for (int level = LEVEL_BEGINNER; level < LEVEL_COUNT; level++) {
    CHECK(combo_throw_time_ms(&four, level, 0) > combo_throw_time_ms(&one_two, level, 0));
  }
}

static void test_harder_levels_leave_less_time_to_throw(void) {
  const BoxingCombo one_two = { .moves = { 1, 2 }, .num_moves = 2 };
  CHECK(combo_throw_time_ms(&one_two, LEVEL_BEGINNER, 0) >
        combo_throw_time_ms(&one_two, LEVEL_FIGHTER, 0));
  CHECK(combo_throw_time_ms(&one_two, LEVEL_FIGHTER, 0) >
        combo_throw_time_ms(&one_two, LEVEL_PRO, 0));
  // Even with the random part, Pro's slowest wait beats Beginner's quickest.
  uint32_t slowest_pro = 0;
  for (uint32_t jitter = 0; jitter < 5000; jitter += 7) {
    uint32_t wait = combo_throw_time_ms(&one_two, LEVEL_PRO, jitter);
    slowest_pro = wait > slowest_pro ? wait : slowest_pro;
  }
  CHECK(slowest_pro < combo_throw_time_ms(&one_two, LEVEL_BEGINNER, 0));
  CHECK(combo_throw_time_ms(&one_two, LEVEL_FIGHTER, 0) !=
        combo_throw_time_ms(&one_two, LEVEL_FIGHTER, 700));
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
  CHECK_EQ(s.level, LEVEL_FIGHTER);
  CHECK(!s.reminder_on);  // nobody gets nagged without asking
  CHECK_EQ(s.reminder_min, 18 * 60);
}

static void test_level_and_reminder_round_trip(void) {
  fake_persist_reset();
  WorkoutSettings saved = {
    .rounds = 3, .round_secs = 180, .rest_secs = 60,
    .level = LEVEL_PRO, .reminder_on = true, .reminder_min = 7 * 60 + 30,
  };
  settings_save(&saved);
  WorkoutSettings s;
  settings_load(&s);
  CHECK_EQ(s.level, LEVEL_PRO);
  CHECK(s.reminder_on);
  CHECK_EQ(s.reminder_min, 7 * 60 + 30);
}

static void test_corrupt_level_and_reminder_fall_back(void) {
  fake_persist_reset();
  WorkoutSettings bad = {
    .rounds = 3, .round_secs = 180, .rest_secs = 60,
    .level = 7, .reminder_on = true, .reminder_min = 17,
  };
  settings_save(&bad);
  WorkoutSettings s;
  settings_load(&s);
  CHECK_EQ(s.level, LEVEL_FIGHTER);
  CHECK_EQ(s.reminder_min, 18 * 60);
}

static void test_reminder_time_steps_wrap_around_midnight(void) {
  CHECK_EQ(settings_step_reminder(18 * 60, 1), 18 * 60 + 15);
  CHECK_EQ(settings_step_reminder(18 * 60, -1), 17 * 60 + 45);
  CHECK_EQ(settings_step_reminder(23 * 60 + 45, 1), 0);
  CHECK_EQ(settings_step_reminder(0, -1), 23 * 60 + 45);
}

static void test_format_clock(void) {
  char buf[12];
  format_clock(18 * 60, false, buf, sizeof(buf));
  CHECK_STR(buf, "6:00 PM");
  format_clock(0, false, buf, sizeof(buf));
  CHECK_STR(buf, "12:00 AM");
  format_clock(12 * 60, false, buf, sizeof(buf));
  CHECK_STR(buf, "12:00 PM");
  format_clock(7 * 60 + 30, false, buf, sizeof(buf));
  CHECK_STR(buf, "7:30 AM");
  format_clock(18 * 60, true, buf, sizeof(buf));
  CHECK_STR(buf, "18:00");
  format_clock(5, true, buf, sizeof(buf));
  CHECK_STR(buf, "00:05");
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

// --- Burnout and heart rate ---

static const WorkoutSettings TWO_FIGHTER_ROUNDS = {
  .rounds = 2, .round_secs = 30, .rest_secs = 15, .level = LEVEL_FIGHTER,
};

static void test_the_last_round_ends_in_a_burnout(void) {
  Session s;
  session_start(&s, &TWO_FIGHTER_ROUNDS);
  tick_n(&s, 3 + 20);        // round 1, 10 seconds left
  CHECK(!session_in_burnout(&s));
  tick_n(&s, 10 + 15 + 19);  // round 2, 11 seconds left
  CHECK(!session_in_burnout(&s));
  tick_n(&s, 1);             // 10 seconds left in the last round
  CHECK(session_in_burnout(&s));
  CHECK(!session_can_call(&s, 100));
}

static void test_beginners_get_no_burnout(void) {
  const WorkoutSettings one_beginner_round = {
    .rounds = 1, .round_secs = 30, .rest_secs = 15, .level = LEVEL_BEGINNER,
  };
  Session s;
  session_start(&s, &one_beginner_round);
  tick_n(&s, 3 + 25);  // 5 seconds left
  CHECK(!session_in_burnout(&s));
  CHECK(session_can_call(&s, 1000));
}

static void test_heart_rate_averages_and_peaks_during_the_workout(void) {
  Session s;
  session_start(&s, &TWO_FIGHTER_ROUNDS);
  session_record_heart_rate(&s, 150);  // still counting down: ignored
  tick_n(&s, 3);
  session_record_heart_rate(&s, 120);
  session_record_heart_rate(&s, 0);    // no reading: ignored
  session_record_heart_rate(&s, 160);
  CHECK_EQ(session_avg_heart_rate(&s), 140);
  CHECK_EQ(s.hr_peak, 160);
}

static void test_no_heart_rate_readings_means_no_average(void) {
  Session s;
  session_start(&s, &TWO_FIGHTER_ROUNDS);
  tick_n(&s, 3);
  CHECK_EQ(session_avg_heart_rate(&s), 0);
  CHECK_EQ(s.hr_peak, 0);
}

// --- History and streaks ---

static void test_day_index_counts_days_since_1970(void) {
  CHECK_EQ(history_day_index(1970, 1, 1), 0);
  CHECK_EQ(history_day_index(2000, 3, 1), 11017);
  CHECK_EQ(history_day_index(2024, 2, 29), 19782);
  CHECK_EQ(history_day_index(2026, 12, 2), 20789);
  CHECK_EQ(history_day_index(2027, 1, 1), 20819);
}

static void test_day_of_a_timestamp_uses_the_local_date(void) {
  CHECK_EQ(history_day_of(1796223600), 20789);     // 2026-12-02 15:00
  CHECK_EQ(history_day_of(1796169600 - 1), 20788); // 2026-12-01 23:59:59
}

static void test_weekday(void) {
  CHECK_EQ(history_weekday(0), 4);      // 1970-01-01 was a Thursday
  CHECK_EQ(history_weekday(20789), 3);  // 2026-12-02 is a Wednesday
}

static void test_streak_grows_on_consecutive_days(void) {
  History h = { 0 };
  history_record(&h, 100, 3, 200);
  CHECK_EQ(history_streak(&h, 100), 1);
  history_record(&h, 101, 1, 50);
  CHECK_EQ(history_streak(&h, 101), 2);
  history_record(&h, 101, 2, 80);  // a second workout the same day
  CHECK_EQ(history_streak(&h, 101), 2);
}

static void test_streak_lasts_until_the_end_of_the_next_day(void) {
  History h = { 0 };
  history_record(&h, 100, 1, 10);
  CHECK_EQ(history_streak(&h, 101), 1);
  CHECK_EQ(history_streak(&h, 102), 0);
}

static void test_a_missed_day_restarts_the_streak(void) {
  History h = { 0 };
  history_record(&h, 100, 1, 10);
  history_record(&h, 101, 1, 10);
  history_record(&h, 103, 1, 10);
  CHECK_EQ(history_streak(&h, 103), 1);
}

static void test_false_starts_add_punches_but_no_streak_day(void) {
  History h = { 0 };
  history_record(&h, 100, 0, 12);
  CHECK_EQ(history_streak(&h, 100), 0);
  CHECK(!history_trained_on(&h, 100));
  HistoryDay week[HISTORY_DAYS];
  history_week(&h, 100, week);
  CHECK_EQ(week[6].punches, 12);
  CHECK_EQ(week[6].workouts, 0);
}

static void test_week_lists_the_last_seven_days_oldest_first(void) {
  History h = { 0 };
  history_record(&h, 96, 2, 100);
  history_record(&h, 101, 3, 300);
  history_record(&h, 101, 1, 20);
  HistoryDay week[HISTORY_DAYS];
  history_week(&h, 101, week);
  CHECK_EQ(week[0].day, 95);
  CHECK_EQ(week[1].day, 96);
  CHECK_EQ(week[1].punches, 100);
  CHECK_EQ(week[1].workouts, 1);
  CHECK_EQ(week[3].day, 98);
  CHECK_EQ(week[3].punches, 0);
  CHECK_EQ(week[6].day, 101);
  CHECK_EQ(week[6].punches, 320);
  CHECK_EQ(week[6].workouts, 2);
  CHECK_EQ(week[6].rounds, 4);
}

static void test_week_ignores_a_day_from_the_week_before(void) {
  History h = { 0 };
  history_record(&h, 94, 1, 999);  // shares day 101's slot, but a week earlier
  HistoryDay week[HISTORY_DAYS];
  history_week(&h, 101, week);
  CHECK_EQ(week[6].day, 101);
  CHECK_EQ(week[6].punches, 0);
  CHECK(!history_trained_on(&h, 101));
}

static void test_history_round_trips_through_storage(void) {
  fake_persist_reset();
  History saved = { 0 };
  history_record(&saved, 200, 3, 321);
  history_save(&saved);
  History loaded;
  history_load(&loaded);
  CHECK_EQ(history_streak(&loaded, 200), 1);
  CHECK(history_trained_on(&loaded, 200));
}

static void test_history_starts_empty(void) {
  fake_persist_reset();
  History h;
  memset(&h, 0xAB, sizeof(h));
  history_load(&h);
  CHECK_EQ(history_streak(&h, 200), 0);
  CHECK(!history_trained_on(&h, 200));
}

// --- Daily reminder ---

#define DEC_2_1500 1796223600  // 2026-12-02 15:00 (UTC is local time here)
#define DEC_2_1800 1796234400
#define DEC_2_1900 1796238000
#define DEC_3_1800 1796320800
#define DEC_8_1800 1796752800
#define DEC_9_1800 1796839200

static void test_reminders_start_today_while_the_time_is_ahead(void) {
  time_t times[REMINDER_DAYS];
  CHECK_EQ(reminder_upcoming(DEC_2_1500, 18 * 60, false, times, REMINDER_DAYS), REMINDER_DAYS);
  CHECK_EQ(times[0], DEC_2_1800);
  CHECK_EQ(times[1], DEC_3_1800);
  CHECK_EQ(times[6], DEC_8_1800);
}

static void test_reminders_skip_today_once_trained(void) {
  time_t times[REMINDER_DAYS];
  CHECK_EQ(reminder_upcoming(DEC_2_1500, 18 * 60, true, times, REMINDER_DAYS), REMINDER_DAYS);
  CHECK_EQ(times[0], DEC_3_1800);
  CHECK_EQ(times[6], DEC_9_1800);
}

static void test_reminders_skip_today_once_its_time_has_passed(void) {
  time_t times[REMINDER_DAYS];
  reminder_upcoming(DEC_2_1900, 18 * 60, false, times, REMINDER_DAYS);
  CHECK_EQ(times[0], DEC_3_1800);
}

static void test_reschedule_sets_one_wakeup_per_day(void) {
  fake_wakeup_reset();
  WorkoutSettings s = { .reminder_on = true, .reminder_min = 18 * 60 };
  reminder_reschedule(&s, DEC_2_1500, false);
  reminder_reschedule(&s, DEC_2_1500, false);  // again: replaces, never piles up
  CHECK_EQ(fake_wakeup_count(), REMINDER_DAYS);
  CHECK_EQ(fake_wakeup_time(0), DEC_2_1800);
}

static void test_turning_the_reminder_off_cancels_every_wakeup(void) {
  fake_wakeup_reset();
  WorkoutSettings s = { .reminder_on = true, .reminder_min = 18 * 60 };
  reminder_reschedule(&s, DEC_2_1500, false);
  s.reminder_on = false;
  reminder_reschedule(&s, DEC_2_1500, false);
  CHECK_EQ(fake_wakeup_count(), 0);
}

// Clocks in New York spring forward on Sunday 2026-03-08; 6 PM stays 6 PM.
static void test_reminders_keep_their_local_time_across_daylight_saving(void) {
  setenv("TZ", "America/New_York", 1);
  tzset();
  time_t times[REMINDER_DAYS];
  reminder_upcoming(1772913600, 18 * 60, false, times, REMINDER_DAYS);  // Sat 3/7 15:00 EST
  CHECK_EQ(times[0], 1772924400);  // Sat 3/7 18:00 EST
  CHECK_EQ(times[1], 1773007200);  // Sun 3/8 18:00 EDT
  CHECK_EQ(times[2], 1773093600);  // Mon 3/9 18:00 EDT
  CHECK_EQ(times[6], 1773439200);  // Fri 3/13 18:00 EDT
  setenv("TZ", "UTC", 1);
  tzset();
}

static void test_a_clash_tries_later_slots_until_one_is_free(void) {
  fake_wakeup_reset();
  fake_wakeup_block(DEC_2_1800);
  fake_wakeup_block(DEC_2_1800 + 120);
  WorkoutSettings s = { .reminder_on = true, .reminder_min = 18 * 60 };
  reminder_reschedule(&s, DEC_2_1500, false);
  CHECK_EQ(fake_wakeup_count(), REMINDER_DAYS);
  CHECK_EQ(fake_wakeup_time(0), DEC_2_1800 + 240);
}

static void test_a_clashing_wakeup_moves_two_minutes_later(void) {
  fake_wakeup_reset();
  fake_wakeup_block(DEC_2_1800);  // another app already wakes up then
  WorkoutSettings s = { .reminder_on = true, .reminder_min = 18 * 60 };
  reminder_reschedule(&s, DEC_2_1500, false);
  CHECK_EQ(fake_wakeup_count(), REMINDER_DAYS);
  CHECK_EQ(fake_wakeup_time(0), DEC_2_1800 + 120);
  CHECK_EQ(fake_wakeup_time(1), DEC_3_1800);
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

  test_beginner_only_gets_short_combos_of_punches_1_to_4();
  test_fighter_adds_uppercuts_and_defense_but_no_pro_combos();
  test_pro_calls_pro_only_combos();
  test_longer_combos_get_more_time_to_throw();
  test_harder_levels_leave_less_time_to_throw();

  test_fresh_install_gets_defaults();
  test_level_and_reminder_round_trip();
  test_corrupt_level_and_reminder_fall_back();
  test_reminder_time_steps_wrap_around_midnight();
  test_format_clock();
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

  test_the_last_round_ends_in_a_burnout();
  test_beginners_get_no_burnout();
  test_heart_rate_averages_and_peaks_during_the_workout();
  test_no_heart_rate_readings_means_no_average();

  test_day_index_counts_days_since_1970();
  test_day_of_a_timestamp_uses_the_local_date();
  test_weekday();
  test_streak_grows_on_consecutive_days();
  test_streak_lasts_until_the_end_of_the_next_day();
  test_a_missed_day_restarts_the_streak();
  test_false_starts_add_punches_but_no_streak_day();
  test_week_lists_the_last_seven_days_oldest_first();
  test_week_ignores_a_day_from_the_week_before();
  test_history_round_trips_through_storage();
  test_history_starts_empty();

  test_reminders_start_today_while_the_time_is_ahead();
  test_reminders_skip_today_once_trained();
  test_reminders_skip_today_once_its_time_has_passed();
  test_reschedule_sets_one_wakeup_per_day();
  test_turning_the_reminder_off_cancels_every_wakeup();
  test_a_clashing_wakeup_moves_two_minutes_later();
  test_a_clash_tries_later_slots_until_one_is_free();
  test_reminders_keep_their_local_time_across_daylight_saving();

  printf("%d checks, %d failures\n", s_checks, s_failures);
  return s_failures == 0 ? 0 : 1;
}
