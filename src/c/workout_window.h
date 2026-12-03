#pragma once

#include <pebble.h>
#include "settings.h"

// Runs a workout: countdown, then rounds and rests until the last bell.
void workout_window_push(const WorkoutSettings *settings);
