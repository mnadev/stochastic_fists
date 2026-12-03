#include "combos.h"

static const uint32_t PAT_BELL[] = { 1000 };
// Twelve 40ms pulses: a rattle that is far too fast to count as taps.
static const uint32_t PAT_FLUTTER[] = {
  40, 40, 40, 40, 40, 40, 40, 40, 40, 40, 40, 40,
  40, 40, 40, 40, 40, 40, 40, 40, 40, 40, 40,
};

const VibePattern VP_BELL    = { .durations = PAT_BELL,    .num_segments = ARRAY_LENGTH(PAT_BELL) };
const VibePattern VP_FLUTTER = { .durations = PAT_FLUTTER, .num_segments = ARRAY_LENGTH(PAT_FLUTTER) };

// Curated combos with real body mechanics, written in boxing numbers. Each is
// tagged with the easiest level that calls it; harder levels call everything
// below them too.
static const BoxingCombo COMBOS[] = {
  // Beginner: punches 1-4, at most three at a time.
  { { 1, 1 },                         2, LEVEL_BEGINNER },
  { { 1, 2 },                         2, LEVEL_BEGINNER },
  { { 2, 3 },                         2, LEVEL_BEGINNER },
  { { 3, 4 },                         2, LEVEL_BEGINNER },
  { { 1, 1, 2 },                      3, LEVEL_BEGINNER },
  { { 1, 2, 3 },                      3, LEVEL_BEGINNER },
  { { 2, 3, 2 },                      3, LEVEL_BEGINNER },
  // Fighter: uppercuts, slips, rolls and four-move combos.
  { { 1, 2, 5 },                      3, LEVEL_FIGHTER },
  { { 5, 6 },                         2, LEVEL_FIGHTER },
  { { 1, 2, 3, 2 },                   4, LEVEL_FIGHTER },
  { { 1, 2, 3, 4 },                   4, LEVEL_FIGHTER },
  { { 1, 6, 3, 2 },                   4, LEVEL_FIGHTER },
  { { MOVE_SLIP, 2 },                 2, LEVEL_FIGHTER },
  { { MOVE_SLIP, 1, 2 },              3, LEVEL_FIGHTER },
  { { MOVE_ROLL, 3, 2 },              3, LEVEL_FIGHTER },
  { { 1, 2, MOVE_ROLL, 3 },           4, LEVEL_FIGHTER },
  // Pro: longer chains with defense in the middle.
  { { 5, 2, 3, 2 },                   4, LEVEL_PRO },
  { { 3, 6, 3, 2 },                   4, LEVEL_PRO },
  { { 1, 2, 3, MOVE_ROLL },           4, LEVEL_PRO },
  { { 1, 2, MOVE_SLIP, 2 },           4, LEVEL_PRO },
  { { MOVE_SLIP, MOVE_ROLL, 3, 2 },   4, LEVEL_PRO },
};

// After a call: time to throw it and reset, per level. A base, a bit more for
// each move, and a random extra so calls never fall on a predictable beat.
static const uint16_t THROW_BASE_MS[LEVEL_COUNT]     = { 2500, 1500, 800 };
static const uint16_t THROW_PER_MOVE_MS[LEVEL_COUNT] = { 400, 350, 250 };
static const uint16_t THROW_JITTER_MS[LEVEL_COUNT]   = { 1500, 1500, 1000 };

static const char *const LEVEL_NAMES[LEVEL_COUNT] = { "Beginner", "Fighter", "Pro" };
static const char *const LEVEL_DESCRIPTIONS[LEVEL_COUNT] = {
  "Punches 1-4, time to throw",
  "Every punch, slips and rolls",
  "Longer combos, faster calls",
};

static const char *const MOVE_NAMES[] = {
  "", "Jab", "Cross", "Lead hook", "Rear hook", "Lead uppercut", "Rear uppercut", "Slip", "Roll",
};
static const char *const MOVE_SHORT_NAMES[] = {
  "", "JAB", "CROSS", "HOOK", "HOOK", "UPPER", "UPPER", "SLIP", "ROLL",
};

static void call_push(ComboCall *call, uint32_t ms) {
  if (call->num_segments < MAX_CALL_SEGMENTS) {
    call->durations[call->num_segments++] = ms;
    call->total_ms += ms;
  }
}

static void call_push_buzzes(ComboCall *call, int count, uint32_t on_ms, uint32_t off_ms) {
  for (int i = 0; i < count; i++) {
    if (i > 0) {
      call_push(call, off_ms);
    }
    call_push(call, on_ms);
  }
}

void combo_call_build(const BoxingCombo *combo, ComboCall *call) {
  call->num_segments = 0;
  call->total_ms = 0;
  for (int m = 0; m < combo->num_moves; m++) {
    if (m > 0) {
      call_push(call, MOVE_GAP_MS);
    }
    call->move_start_ms[m] = call->total_ms;

    const uint8_t move = combo->moves[m];
    if (move_is_punch(move)) {
      call_push_buzzes(call, move, TAP_ON_MS, TAP_OFF_MS);
    } else {
      call_push_buzzes(call, move == MOVE_ROLL ? 2 : 1, LONG_ON_MS, LONG_OFF_MS);
    }
  }
}

VibePattern combo_call_pattern(const ComboCall *call) {
  return (VibePattern) { .durations = call->durations, .num_segments = call->num_segments };
}

bool move_is_punch(uint8_t move) {
  return move >= MOVE_JAB && move <= MOVE_REAR_UPPERCUT;
}

const char *move_name(uint8_t move) {
  return move <= MOVE_ROLL ? MOVE_NAMES[move] : "";
}

const char *move_short_name(uint8_t move) {
  return move <= MOVE_ROLL ? MOVE_SHORT_NAMES[move] : "";
}

int combo_punch_count(const BoxingCombo *combo) {
  int punches = 0;
  for (int m = 0; m < combo->num_moves; m++) {
    punches += move_is_punch(combo->moves[m]);
  }
  return punches;
}

int combos_count(void) {
  return ARRAY_LENGTH(COMBOS);
}

const BoxingCombo *combos_get(int index) {
  return &COMBOS[index];
}

const BoxingCombo *combos_get_random(const BoxingCombo *previous, Level level) {
  // Pick evenly among the combos this level calls, other than the last one.
  const BoxingCombo *choices[ARRAY_LENGTH(COMBOS)];
  int count = 0;
  for (unsigned i = 0; i < ARRAY_LENGTH(COMBOS); i++) {
    if (COMBOS[i].level <= level && &COMBOS[i] != previous) {
      choices[count++] = &COMBOS[i];
    }
  }
  return choices[rand() % count];
}

uint32_t combo_throw_time_ms(const BoxingCombo *combo, Level level, uint32_t jitter) {
  return THROW_BASE_MS[level] + THROW_PER_MOVE_MS[level] * combo->num_moves +
         jitter % THROW_JITTER_MS[level];
}

const char *level_name(Level level) {
  return level < LEVEL_COUNT ? LEVEL_NAMES[level] : "";
}

const char *level_description(Level level) {
  return level < LEVEL_COUNT ? LEVEL_DESCRIPTIONS[level] : "";
}
