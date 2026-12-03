#pragma once

#include <pebble.h>
#include "history.h"
#include "session.h"
#include "settings.h"

// App-wide state shared by the windows, and the hooks that keep the daily
// reminder and the phone's timeline pins in step with it.
WorkoutSettings *app_settings(void);
const History *app_history(void);
int app_today(void);

// Saves the settings, then reschedules the reminder and updates the phone.
void app_settings_changed(void);

// Records a finished (or stopped) workout; returns the streak after it.
int app_record_workout(const Session *session);
