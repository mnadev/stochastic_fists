// Records wakeups instead of scheduling them, with the watch's limits: at most
// 8 per app, and none within a minute of another app's wakeup.
#include <pebble.h>

#define FAKE_WAKEUP_MAX 8
#define FAKE_BLOCKED_MAX 4

static time_t s_times[FAKE_WAKEUP_MAX];
static int s_count;
static time_t s_blocked[FAKE_BLOCKED_MAX];  // other apps' wakeups
static int s_blocked_count;

void fake_wakeup_reset(void) {
  s_count = 0;
  s_blocked_count = 0;
}

void fake_wakeup_block(time_t timestamp) {
  if (s_blocked_count < FAKE_BLOCKED_MAX) {
    s_blocked[s_blocked_count++] = timestamp;
  }
}

int fake_wakeup_count(void) {
  return s_count;
}

time_t fake_wakeup_time(int index) {
  return s_times[index];
}

WakeupId wakeup_schedule(time_t timestamp, int32_t cookie, bool notify_if_missed) {
  (void)cookie;
  (void)notify_if_missed;
  for (int i = 0; i < s_blocked_count; i++) {
    if (labs((long)(timestamp - s_blocked[i])) < 60) {
      return E_RANGE;
    }
  }
  if (s_count >= FAKE_WAKEUP_MAX) {
    return E_OUT_OF_RESOURCES;
  }
  s_times[s_count++] = timestamp;
  return s_count;
}

void wakeup_cancel_all(void) {
  s_count = 0;
}
