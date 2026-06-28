#pragma once

#include <pebble.h>

typedef struct {
  char *combo_text;
  const VibePattern **patterns;
  int num_punches;
} BoxingCombo;

// Haptic dictionary. Durations are alternating ON / OFF / ON in ms.
extern const VibePattern VP_JAB;       // 1 - quick sharp tap
extern const VibePattern VP_CROSS;     // 2 - long strong tap (power hand)
extern const VibePattern VP_HOOK;      // 3 / 4 - double hit
extern const VibePattern VP_UPPERCUT;  // 5 / 6 - rising rhythm
extern const VibePattern VP_SLIP;      // defensive slip - long sweep
extern const VibePattern VP_ROLL;      // defensive roll - double sweep
extern const VibePattern VP_WARN;      // end-of-round warning - rapid pulsing

int combos_count(void);
const BoxingCombo *combos_get(int index);
const BoxingCombo *combos_get_random(void);

// Total time (ms) the motor is busy for a pattern (sum of all segments).
uint32_t vibe_pattern_total_ms(const VibePattern *pattern);
