#pragma once

#include <pebble.h>
#include "session.h"

// The end-of-workout summary, with the streak the workout kept going. Keeps
// its own copy of the session's stats.
void done_window_push(const Session *session, int streak);
