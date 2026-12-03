#include "session.h"

void session_start(Session *session, const WorkoutSettings *settings) {
  *session = (Session) {
    .settings = *settings,
    .phase = PHASE_COUNTDOWN,
    .round = 1,
    .remaining = SESSION_COUNTDOWN_SECS,
  };
}

static uint8_t start_round(Session *session) {
  session->phase = PHASE_ROUND;
  session->remaining = session->settings.round_secs;
  return SESSION_EVENT_BELL | SESSION_EVENT_PHASE;
}

static uint8_t finish_round(Session *session) {
  session->rounds_completed++;
  if (session->round >= session->settings.rounds) {
    session->phase = PHASE_DONE;
    session->completed = true;
    return SESSION_EVENT_BELL | SESSION_EVENT_PHASE | SESSION_EVENT_DONE;
  }
  session->round++;
  session->phase = PHASE_REST;
  session->remaining = session->settings.rest_secs;
  return SESSION_EVENT_BELL | SESSION_EVENT_PHASE;
}

uint8_t session_tick(Session *session) {
  if (session->phase == PHASE_DONE) {
    return SESSION_EVENT_NONE;
  }

  session->remaining--;
  if (session->phase != PHASE_COUNTDOWN) {
    session->elapsed_secs++;
  }

  if (session->remaining > 0) {
    bool warn = session->phase != PHASE_COUNTDOWN && session->remaining == SESSION_WARNING_SECS;
    return warn ? SESSION_EVENT_WARNING : SESSION_EVENT_NONE;
  }

  switch (session->phase) {
    case PHASE_ROUND:
      return finish_round(session);
    case PHASE_COUNTDOWN:
    case PHASE_REST:
      return start_round(session);
    default:
      return SESSION_EVENT_NONE;
  }
}

uint8_t session_skip_rest(Session *session) {
  return session->phase == PHASE_REST ? start_round(session) : SESSION_EVENT_NONE;
}

uint8_t session_end(Session *session) {
  if (session->phase == PHASE_DONE) {
    return SESSION_EVENT_NONE;
  }
  session->phase = PHASE_DONE;
  return SESSION_EVENT_PHASE | SESSION_EVENT_DONE;
}

int session_phase_secs(const Session *session) {
  switch (session->phase) {
    case PHASE_COUNTDOWN:
      return SESSION_COUNTDOWN_SECS;
    case PHASE_ROUND:
      return session->settings.round_secs;
    case PHASE_REST:
      return session->settings.rest_secs;
    default:
      return 0;
  }
}

bool session_can_call(const Session *session, uint32_t call_ms) {
  if (session->phase != PHASE_ROUND || session_in_burnout(session)) {
    return false;
  }
  // The next signal is the 10-second warning, or the bell once that has passed.
  int next_signal_secs = session->remaining > SESSION_WARNING_SECS
                         ? session->remaining - SESSION_WARNING_SECS
                         : session->remaining;
  return call_ms + SESSION_CALL_MARGIN_MS <= (uint32_t)next_signal_secs * 1000;
}

void session_record_call(Session *session, const BoxingCombo *combo) {
  session->combos++;
  session->punches += combo_punch_count(combo);
}

bool session_in_burnout(const Session *session) {
  return session->phase == PHASE_ROUND && session->round == session->settings.rounds &&
         session->settings.level != LEVEL_BEGINNER &&
         session->remaining <= SESSION_WARNING_SECS;
}

void session_record_heart_rate(Session *session, int bpm) {
  if (bpm <= 0 || (session->phase != PHASE_ROUND && session->phase != PHASE_REST)) {
    return;
  }
  session->hr_samples++;
  session->hr_sum += bpm;
  if (bpm > session->hr_peak) {
    session->hr_peak = bpm;
  }
}

int session_avg_heart_rate(const Session *session) {
  return session->hr_samples ? session->hr_sum / session->hr_samples : 0;
}
