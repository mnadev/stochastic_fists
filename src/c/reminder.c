#include "reminder.h"

#define DAY_SECS (24 * 60 * 60)

// Wakeups need a minute to themselves. When another app's is too close, the
// reminder tries a little later.
static const int16_t CLASH_OFFSETS_SECS[] = { 0, 120, 240, 360 };

int reminder_upcoming(time_t now, int minute_of_day, bool trained_today, time_t *out, int max) {
  // Whole days added to today's noon stay on the right date even when daylight
  // saving moves the clock by an hour.
  struct tm noon = *localtime(&now);
  noon.tm_hour = 12;
  noon.tm_min = 0;
  noon.tm_sec = 0;
  const time_t today_noon = mktime(&noon);

  int count = 0;
  for (int day = 0; count < max; day++) {
    // Each date's own daylight saving comes from localtime; the watch's mktime
    // takes it as given rather than working it out.
    const time_t day_noon = today_noon + day * DAY_SECS;
    struct tm local = *localtime(&day_noon);
    local.tm_hour = minute_of_day / 60;
    local.tm_min = minute_of_day % 60;
    local.tm_sec = 0;
    const time_t at = mktime(&local);
    if (day == 0 && (trained_today || at <= now)) {
      continue;
    }
    out[count++] = at;
  }
  return count;
}

void reminder_reschedule(const WorkoutSettings *settings, time_t now, bool trained_today) {
  wakeup_cancel_all();
  if (!settings->reminder_on) {
    return;
  }
  time_t times[REMINDER_DAYS];
  const int count = reminder_upcoming(now, settings->reminder_min, trained_today, times,
                                      REMINDER_DAYS);
  for (int i = 0; i < count; i++) {
    for (unsigned k = 0; k < ARRAY_LENGTH(CLASH_OFFSETS_SECS); k++) {
      if (wakeup_schedule(times[i] + CLASH_OFFSETS_SECS[k], 0, false) != E_RANGE) {
        break;
      }
    }
  }
}
