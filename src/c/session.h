#pragma once

#include <pebble.h>
#include "combos.h"
#include "settings.h"

// The workout as a state machine that advances one second per tick. It knows
// nothing about windows or timers; the workout window drives it and reacts to
// the events each step returns.
typedef enum {
  PHASE_COUNTDOWN,
  PHASE_ROUND,
  PHASE_REST,
  PHASE_DONE,
} SessionPhase;

enum {
  SESSION_EVENT_NONE    = 0,
  SESSION_EVENT_BELL    = 1 << 0,  // a round started or ended
  SESSION_EVENT_WARNING = 1 << 1,  // 10 seconds left in a round or rest
  SESSION_EVENT_PHASE   = 1 << 2,  // the phase changed
  SESSION_EVENT_DONE    = 1 << 3,  // the workout is over
};

#define SESSION_COUNTDOWN_SECS 3
#define SESSION_WARNING_SECS   10
// A combo call must finish this long before the next bell or warning.
#define SESSION_CALL_MARGIN_MS 1000

typedef struct {
  WorkoutSettings settings;
  SessionPhase phase;
  int round;             // 1-based: the current round, or the next one while resting
  int remaining;         // seconds left in the current phase
  int rounds_completed;
  int elapsed_secs;      // time spent in rounds and rests (not the countdown)
  int combos;
  int punches;
  bool completed;        // every round was finished
  int hr_samples;        // heart rate readings taken in rounds and rests
  int hr_sum;
  int hr_peak;
} Session;

void session_start(Session *session, const WorkoutSettings *settings);
uint8_t session_tick(Session *session);
uint8_t session_skip_rest(Session *session);
uint8_t session_end(Session *session);

// Length of the current phase in seconds, for progress drawing.
int session_phase_secs(const Session *session);

// Whether a call of `call_ms` fits before the next bell or warning.
bool session_can_call(const Session *session, uint32_t call_ms);
void session_record_call(Session *session, const BoxingCombo *combo);

// The last 10 seconds of a Fighter or Pro workout's last round: no calls, just
// nonstop punches until the bell.
bool session_in_burnout(const Session *session);

// Heart rate readings count only during rounds and rests; 0 means no reading.
void session_record_heart_rate(Session *session, int bpm);
int session_avg_heart_rate(const Session *session);  // 0 with no readings
