#include "combos.h"

// Each pattern is tuned to feel distinct on the wrist: different lengths and
// rhythms so a fighter can tell punches apart without looking.
static const uint32_t PAT_JAB[]      = { 180 };
static const uint32_t PAT_CROSS[]    = { 330 };
static const uint32_t PAT_HOOK[]     = { 140, 90, 140 };
static const uint32_t PAT_UPPERCUT[] = { 90, 70, 90, 70, 240 };
static const uint32_t PAT_SLIP[]     = { 520 };
static const uint32_t PAT_ROLL[]     = { 240, 110, 240 };
static const uint32_t PAT_WARN[]     = { 200, 120, 200, 120, 200, 120, 200 };

const VibePattern VP_JAB      = { .durations = PAT_JAB,      .num_segments = ARRAY_LENGTH(PAT_JAB) };
const VibePattern VP_CROSS    = { .durations = PAT_CROSS,    .num_segments = ARRAY_LENGTH(PAT_CROSS) };
const VibePattern VP_HOOK     = { .durations = PAT_HOOK,     .num_segments = ARRAY_LENGTH(PAT_HOOK) };
const VibePattern VP_UPPERCUT = { .durations = PAT_UPPERCUT, .num_segments = ARRAY_LENGTH(PAT_UPPERCUT) };
const VibePattern VP_SLIP     = { .durations = PAT_SLIP,     .num_segments = ARRAY_LENGTH(PAT_SLIP) };
const VibePattern VP_ROLL     = { .durations = PAT_ROLL,     .num_segments = ARRAY_LENGTH(PAT_ROLL) };
const VibePattern VP_WARN     = { .durations = PAT_WARN,     .num_segments = ARRAY_LENGTH(PAT_WARN) };

// Boxing numbering: 1 jab, 2 cross, 3 lead hook, 4 rear hook,
// 5 lead uppercut, 6 rear uppercut. Lead/rear share a haptic feel.
static const VibePattern *C_1_2[]         = { &VP_JAB, &VP_CROSS };
static const VibePattern *C_1_1_2[]       = { &VP_JAB, &VP_JAB, &VP_CROSS };
static const VibePattern *C_1_2_3[]       = { &VP_JAB, &VP_CROSS, &VP_HOOK };
static const VibePattern *C_1_2_3_2[]     = { &VP_JAB, &VP_CROSS, &VP_HOOK, &VP_CROSS };
static const VibePattern *C_2_3_2[]       = { &VP_CROSS, &VP_HOOK, &VP_CROSS };
static const VibePattern *C_1_2_5[]       = { &VP_JAB, &VP_CROSS, &VP_UPPERCUT };
static const VibePattern *C_1_6_3_2[]     = { &VP_JAB, &VP_UPPERCUT, &VP_HOOK, &VP_CROSS };
static const VibePattern *C_3_4[]         = { &VP_HOOK, &VP_HOOK };
static const VibePattern *C_5_6[]         = { &VP_UPPERCUT, &VP_UPPERCUT };
static const VibePattern *C_1_2_3_4[]     = { &VP_JAB, &VP_CROSS, &VP_HOOK, &VP_HOOK };
static const VibePattern *C_SLIP_2[]      = { &VP_SLIP, &VP_CROSS };
static const VibePattern *C_SLIP_1_2[]    = { &VP_SLIP, &VP_JAB, &VP_CROSS };
static const VibePattern *C_1_2_ROLL_3[]  = { &VP_JAB, &VP_CROSS, &VP_ROLL, &VP_HOOK };
static const VibePattern *C_ROLL_3_2[]    = { &VP_ROLL, &VP_HOOK, &VP_CROSS };

static const BoxingCombo COMBOS[] = {
  { "1 - 2",            C_1_2,        2 },
  { "1 - 1 - 2",        C_1_1_2,      3 },
  { "1 - 2 - 3",        C_1_2_3,      3 },
  { "1 - 2 - 3 - 2",    C_1_2_3_2,    4 },
  { "2 - 3 - 2",        C_2_3_2,      3 },
  { "1 - 2 - 5",        C_1_2_5,      3 },
  { "1 - 6 - 3 - 2",    C_1_6_3_2,    4 },
  { "3 - 4",            C_3_4,        2 },
  { "5 - 6",            C_5_6,        2 },
  { "1 - 2 - 3 - 4",    C_1_2_3_4,    4 },
  { "Slip - 2",         C_SLIP_2,     2 },
  { "Slip - 1 - 2",     C_SLIP_1_2,   3 },
  { "1 - 2 - Roll - 3", C_1_2_ROLL_3, 4 },
  { "Roll - 3 - 2",     C_ROLL_3_2,   3 },
};

int combos_count(void) {
  return ARRAY_LENGTH(COMBOS);
}

const BoxingCombo *combos_get(int index) {
  return &COMBOS[index];
}

const BoxingCombo *combos_get_random(void) {
  return &COMBOS[rand() % ARRAY_LENGTH(COMBOS)];
}

uint32_t vibe_pattern_total_ms(const VibePattern *pattern) {
  uint32_t total = 0;
  for (uint32_t i = 0; i < pattern->num_segments; i++) {
    total += pattern->durations[i];
  }
  return total;
}
