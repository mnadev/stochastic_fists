#pragma once

#include <pebble.h>
#include "settings.h"

// Edit the rounds, round time and rest time. Changes are saved as they are made.
void settings_window_push(WorkoutSettings *settings);
