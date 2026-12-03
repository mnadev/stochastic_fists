#pragma once

#include <pebble.h>
#include "settings.h"

// The daily "time to train" reminder, as wakeups that open the app. A week is
// scheduled ahead, and every launch (including a reminder's) schedules the
// next week again, so it keeps going on its own.
#define REMINDER_DAYS 7

// Fills `out` with the next reminder times, soonest first. Today is skipped
// once trained or once its time has passed. Returns how many were filled.
int reminder_upcoming(time_t now, int minute_of_day, bool trained_today, time_t *out, int max);

// Replaces the app's wakeups with the upcoming reminders (none when off).
void reminder_reschedule(const WorkoutSettings *settings, time_t now, bool trained_today);
