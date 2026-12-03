#include "settings.h"
#include "combos.h"

// Key 1 has always held the round count. v1 stored the lengths as indexes into
// fixed presets (keys 2 and 3); v2 stores seconds (keys 4 and 5). Keys 6-8
// hold the level and the daily reminder.
#define PERSIST_ROUNDS_KEY        1
#define PERSIST_V1_LENGTH_KEY     2
#define PERSIST_V1_REST_KEY       3
#define PERSIST_ROUND_SECS_KEY    4
#define PERSIST_REST_SECS_KEY     5
#define PERSIST_LEVEL_KEY         6
#define PERSIST_REMINDER_ON_KEY   7
#define PERSIST_REMINDER_MIN_KEY  8

#define DEFAULT_ROUNDS        3
#define DEFAULT_ROUND_SECS    180
#define DEFAULT_REST_SECS     60
#define DEFAULT_LEVEL         LEVEL_FIGHTER
#define DEFAULT_REMINDER_MIN  (18 * 60)

static const int V1_ROUND_SECS[] = { 60, 120, 180 };
static const int V1_REST_SECS[]  = { 30, 60, 90 };

static bool is_valid(int value, int min, int max, int step) {
  return value >= min && value <= max && (value - min) % step == 0;
}

static int read_int(uint32_t key, int fallback) {
  return persist_exists(key) ? persist_read_int(key) : fallback;
}

static int read_secs(uint32_t key, uint32_t v1_key, const int *v1_presets, int v1_count,
                     int fallback) {
  if (persist_exists(key)) {
    return persist_read_int(key);
  }
  if (persist_exists(v1_key)) {
    int index = persist_read_int(v1_key);
    return (index >= 0 && index < v1_count) ? v1_presets[index] : fallback;
  }
  return fallback;
}

void settings_load(WorkoutSettings *settings) {
  int rounds = read_int(PERSIST_ROUNDS_KEY, DEFAULT_ROUNDS);
  int round_secs = read_secs(PERSIST_ROUND_SECS_KEY, PERSIST_V1_LENGTH_KEY, V1_ROUND_SECS,
                             ARRAY_LENGTH(V1_ROUND_SECS), DEFAULT_ROUND_SECS);
  int rest_secs = read_secs(PERSIST_REST_SECS_KEY, PERSIST_V1_REST_KEY, V1_REST_SECS,
                            ARRAY_LENGTH(V1_REST_SECS), DEFAULT_REST_SECS);
  int level = read_int(PERSIST_LEVEL_KEY, DEFAULT_LEVEL);
  int reminder_min = read_int(PERSIST_REMINDER_MIN_KEY, DEFAULT_REMINDER_MIN);

  settings->rounds = is_valid(rounds, ROUNDS_MIN, ROUNDS_MAX, 1) ? rounds : DEFAULT_ROUNDS;
  settings->round_secs = is_valid(round_secs, ROUND_SECS_MIN, ROUND_SECS_MAX, ROUND_SECS_STEP)
                         ? round_secs : DEFAULT_ROUND_SECS;
  settings->rest_secs = is_valid(rest_secs, REST_SECS_MIN, REST_SECS_MAX, REST_SECS_STEP)
                        ? rest_secs : DEFAULT_REST_SECS;
  settings->level = is_valid(level, 0, LEVEL_COUNT - 1, 1) ? level : DEFAULT_LEVEL;
  settings->reminder_on = read_int(PERSIST_REMINDER_ON_KEY, 0) != 0;
  settings->reminder_min = is_valid(reminder_min, 0, DAY_MINUTES - 1, REMINDER_STEP_MIN)
                           ? reminder_min : DEFAULT_REMINDER_MIN;
}

void settings_save(const WorkoutSettings *settings) {
  persist_write_int(PERSIST_ROUNDS_KEY, settings->rounds);
  persist_write_int(PERSIST_ROUND_SECS_KEY, settings->round_secs);
  persist_write_int(PERSIST_REST_SECS_KEY, settings->rest_secs);
  persist_write_int(PERSIST_LEVEL_KEY, settings->level);
  persist_write_int(PERSIST_REMINDER_ON_KEY, settings->reminder_on);
  persist_write_int(PERSIST_REMINDER_MIN_KEY, settings->reminder_min);
  persist_delete(PERSIST_V1_LENGTH_KEY);
  persist_delete(PERSIST_V1_REST_KEY);
}

int settings_step(int value, int delta, int min, int max) {
  int next = value + delta;
  if (next < min) {
    return min;
  }
  return next > max ? max : next;
}

int settings_step_reminder(int minute_of_day, int direction) {
  int next = minute_of_day + direction * REMINDER_STEP_MIN;
  return (next % DAY_MINUTES + DAY_MINUTES) % DAY_MINUTES;
}

int settings_total_secs(const WorkoutSettings *settings) {
  return settings->rounds * settings->round_secs +
         (settings->rounds - 1) * settings->rest_secs;
}

void format_mmss(int secs, char *buf, size_t len) {
  if (secs < 0) {
    secs = 0;
  }
  snprintf(buf, len, "%d:%02d", secs / 60, secs % 60);
}

void format_clock(int minute_of_day, bool is_24h, char *buf, size_t len) {
  const int hour = minute_of_day / 60;
  const int minute = minute_of_day % 60;
  if (is_24h) {
    snprintf(buf, len, "%02d:%02d", hour, minute);
  } else {
    snprintf(buf, len, "%d:%02d %s", hour % 12 ? hour % 12 : 12, minute, hour < 12 ? "AM" : "PM");
  }
}
