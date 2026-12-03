#pragma once

#include <pebble.h>

// What the watch remembers about past workouts: totals for each of the last
// seven days and the current streak. Days are counted from 1970-01-01 in
// local time.
#define HISTORY_DAYS 7

typedef struct {
  uint16_t day;
  uint8_t workouts;   // workouts with at least one finished round
  uint8_t rounds;
  uint16_t punches;
} HistoryDay;

typedef struct {
  HistoryDay days[HISTORY_DAYS];  // indexed by day % HISTORY_DAYS
  uint16_t streak;
  uint16_t streak_day;            // the last day that counted toward the streak
} History;

int history_day_index(int year, int month, int mday);
int history_day_of(time_t timestamp);
int history_weekday(int day);  // 0 = Sunday

void history_load(History *history);
void history_save(const History *history);

// A day counts toward the streak once a workout finishes at least one round;
// punches from false starts still count toward the day's total.
void history_record(History *history, int day, int rounds, int punches);

// The streak as of `today`: it survives until the end of the day after the
// last workout, then drops to 0.
int history_streak(const History *history, int today);
bool history_trained_on(const History *history, int day);

// The seven days ending today, oldest first; days without workouts are zero.
void history_week(const History *history, int today, HistoryDay week[HISTORY_DAYS]);
