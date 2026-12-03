#pragma once

#include <pebble.h>
#include "session.h"
#include "settings.h"

// Messages to the phone, which keeps the timeline pins. They wait until the
// phone's script says it is ready (the app works without a phone), and are
// retried a few times if sending fails.
typedef void (*CommReadyHandler)(void);

void comm_init(CommReadyHandler on_ready);
void comm_send_plan(const WorkoutSettings *settings, bool trained_today);
void comm_send_workout(const Session *session, int streak);
