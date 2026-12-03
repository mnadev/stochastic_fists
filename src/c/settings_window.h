#pragma once

#include <pebble.h>
#include "settings.h"

// The menu behind the Down button: the workout (rounds, times, level), the
// daily reminder, and the week's history. Changes are saved as they are made.
void settings_window_push(WorkoutSettings *settings);
