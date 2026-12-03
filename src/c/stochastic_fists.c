#include <pebble.h>
#include "app.h"
#include "comm.h"
#include "home_window.h"
#include "reminder.h"
#include "reminder_window.h"

// Stochastic Fists: a shadowboxing caller you feel instead of read. Combos are
// tapped out in boxing numbers (three taps = 3, the lead hook) so a fighter
// can train to music without looking at the watch.

static WorkoutSettings s_settings;
static History s_history;

WorkoutSettings *app_settings(void) {
  return &s_settings;
}

const History *app_history(void) {
  return &s_history;
}

int app_today(void) {
  return history_day_of(time(NULL));
}

static bool trained_today(void) {
  return history_trained_on(&s_history, app_today());
}

void app_settings_changed(void) {
  settings_save(&s_settings);
  reminder_reschedule(&s_settings, time(NULL), trained_today());
  comm_send_plan(&s_settings, trained_today());
}

int app_record_workout(const Session *session) {
  const int today = app_today();
  history_record(&s_history, today, session->rounds_completed, session->punches);
  history_save(&s_history);
  // Training today means today's reminder is no longer needed.
  reminder_reschedule(&s_settings, time(NULL), trained_today());
  const int streak = history_streak(&s_history, today);
  if (session->rounds_completed > 0) {
    comm_send_workout(session, streak);  // a false start isn't a log entry
  }
  return streak;
}

static void phone_ready(void) {
  comm_send_plan(&s_settings, trained_today());
}

// A reminder came due while the app was already open; line up the next ones.
static void wakeup_handler(WakeupId wakeup_id, int32_t cookie) {
  reminder_reschedule(&s_settings, time(NULL), trained_today());
}

int main(void) {
  srand(time(NULL));
  settings_load(&s_settings);
  history_load(&s_history);
  comm_init(phone_ready);
  wakeup_service_subscribe(wakeup_handler);
  // Every launch schedules the coming week again, so reminders keep going.
  reminder_reschedule(&s_settings, time(NULL), trained_today());

  home_window_push(&s_settings);
  if (launch_reason() == APP_LAUNCH_WAKEUP && s_settings.reminder_on && !trained_today()) {
    reminder_window_push(&s_settings, history_streak(&s_history, app_today()));
  }
  app_event_loop();
  window_stack_pop_all(false);  // each window frees itself on unload
}
