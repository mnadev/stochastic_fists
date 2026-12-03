#pragma once

#include <pebble.h>
#include "settings.h"

// The daily "time to train" alert, shown when a reminder opens the app.
// SELECT starts the workout; BACK closes the app.
void reminder_window_push(WorkoutSettings *settings, int streak);
