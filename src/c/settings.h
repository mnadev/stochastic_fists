#pragma once

#include <pebble.h>

typedef struct {
  int rounds;
  int round_secs;
  int rest_secs;
} WorkoutSettings;

#define ROUNDS_MIN 1
#define ROUNDS_MAX 12
#define ROUND_SECS_MIN  30
#define ROUND_SECS_MAX  300
#define ROUND_SECS_STEP 30
#define REST_SECS_MIN  15
#define REST_SECS_MAX  120
#define REST_SECS_STEP 15

void settings_load(WorkoutSettings *settings);
void settings_save(const WorkoutSettings *settings);

// value + delta, held inside [min, max] so a held button stops at the end.
int settings_step(int value, int delta, int min, int max);

// Every round plus the rests between them (none after the last round).
int settings_total_secs(const WorkoutSettings *settings);

// "M:SS"; negative times show as "0:00".
void format_mmss(int secs, char *buf, size_t len);
