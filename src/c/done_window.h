#pragma once

#include <pebble.h>
#include "session.h"

// The end-of-workout summary. Keeps its own copy of the session's stats.
void done_window_push(const Session *session);
