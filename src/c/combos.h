#pragma once

#include <pebble.h>

// Punches use their boxing numbers (1 jab ... 6 rear uppercut), so a punch's
// value is also how many taps it gets. Defensive moves come after.
typedef enum {
  MOVE_JAB = 1,
  MOVE_CROSS,
  MOVE_LEAD_HOOK,
  MOVE_REAR_HOOK,
  MOVE_LEAD_UPPERCUT,
  MOVE_REAR_UPPERCUT,
  MOVE_SLIP,
  MOVE_ROLL,
} Move;

#define MAX_COMBO_MOVES 4

// Difficulty. Beginner sticks to punches 1-4 in short combos with plenty of
// time to throw; Pro adds harder combos and less time between calls.
typedef enum {
  LEVEL_BEGINNER = 0,
  LEVEL_FIGHTER,
  LEVEL_PRO,
  LEVEL_COUNT
} Level;

typedef struct {
  uint8_t moves[MAX_COMBO_MOVES];
  uint8_t num_moves;
  uint8_t level;  // the easiest level that calls this combo
} BoxingCombo;

// The haptic language. A punch is N quick taps, a slip is one long buzz and a
// roll is two. Moves are separated by a gap that is much longer than the gap
// between taps, so the taps of one number never blur into the next.
#define TAP_ON_MS    90
#define TAP_OFF_MS   160
#define MOVE_GAP_MS  550
#define LONG_ON_MS   450
#define LONG_OFF_MS  200

// Room for four 6-tap punches and the gaps between them.
#define MAX_CALL_SEGMENTS (MAX_COMBO_MOVES * 12)

// A whole combo "called" as one vibe pattern, plus when each move starts so
// the screen can light up each die while its taps play.
typedef struct {
  uint32_t durations[MAX_CALL_SEGMENTS];
  uint32_t num_segments;
  uint32_t move_start_ms[MAX_COMBO_MOVES];
  uint32_t total_ms;
} ComboCall;

void combo_call_build(const BoxingCombo *combo, ComboCall *call);
VibePattern combo_call_pattern(const ComboCall *call);

bool move_is_punch(uint8_t move);
const char *move_name(uint8_t move);        // "Lead hook"
const char *move_short_name(uint8_t move);  // "HOOK"
int combo_punch_count(const BoxingCombo *combo);

int combos_count(void);
const BoxingCombo *combos_get(int index);
// A random combo for `level` that is never the same as `previous`.
const BoxingCombo *combos_get_random(const BoxingCombo *previous, Level level);

// How long the fighter gets to throw a called combo and reset before the next
// call. `jitter` is any random number; it varies the wait within a range.
uint32_t combo_throw_time_ms(const BoxingCombo *combo, Level level, uint32_t jitter);

const char *level_name(Level level);         // "Fighter"
const char *level_description(Level level);  // what the level calls

// Signals that are not moves: the bell starts and ends rounds, the flutter
// means 10 seconds are left.
extern const VibePattern VP_BELL;
extern const VibePattern VP_FLUTTER;
