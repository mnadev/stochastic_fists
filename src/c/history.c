#include "history.h"

#define PERSIST_HISTORY_KEY 9

_Static_assert(sizeof(History) <= PERSIST_DATA_MAX_LENGTH, "History must fit in one persist blob");

// Wraps like a calendar even for days before 1970, which a bad clock could give.
static int wrap(int value, int period) {
  return (value % period + period) % period;
}

static int slot_index(int day) {
  return wrap(day, HISTORY_DAYS);
}

// Days since 1970-01-01 for a calendar date, after Howard Hinnant's
// days_from_civil: count from March so leap days fall at the end of the year.
int history_day_index(int year, int month, int mday) {
  year -= month <= 2;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const int year_of_era = year - era * 400;
  const int day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + mday - 1;
  const int day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  return era * 146097 + day_of_era - 719468;
}

int history_day_of(time_t timestamp) {
  const struct tm *local = localtime(&timestamp);
  return history_day_index(local->tm_year + 1900, local->tm_mon + 1, local->tm_mday);
}

int history_weekday(int day) {
  return wrap(day + 4, 7);  // 1970-01-01 was a Thursday
}

void history_load(History *history) {
  memset(history, 0, sizeof(*history));
  if (persist_get_size(PERSIST_HISTORY_KEY) == (int)sizeof(*history)) {
    persist_read_data(PERSIST_HISTORY_KEY, history, sizeof(*history));
  }
}

void history_save(const History *history) {
  persist_write_data(PERSIST_HISTORY_KEY, history, sizeof(*history));
}

void history_record(History *history, int day, int rounds, int punches) {
  HistoryDay *slot = &history->days[slot_index(day)];
  if (slot->day != day) {
    *slot = (HistoryDay) { .day = day };  // the slot held a day from last week
  }
  const int day_punches = slot->punches + punches;
  slot->punches = day_punches > UINT16_MAX ? UINT16_MAX : day_punches;
  if (rounds <= 0) {
    return;
  }

  const int day_rounds = slot->rounds + rounds;
  slot->rounds = day_rounds > UINT8_MAX ? UINT8_MAX : day_rounds;
  slot->workouts += slot->workouts < UINT8_MAX;
  if (history->streak_day != day) {
    const bool consecutive = history->streak > 0 && history->streak_day + 1 == day;
    history->streak = consecutive ? history->streak + 1 : 1;
    history->streak_day = day;
  }
}

int history_streak(const History *history, int today) {
  const int days_since = today - history->streak_day;
  return (days_since == 0 || days_since == 1) ? history->streak : 0;
}

bool history_trained_on(const History *history, int day) {
  const HistoryDay *slot = &history->days[slot_index(day)];
  return slot->day == day && slot->workouts > 0;
}

void history_week(const History *history, int today, HistoryDay week[HISTORY_DAYS]) {
  for (int i = 0; i < HISTORY_DAYS; i++) {
    const int day = today - (HISTORY_DAYS - 1) + i;
    const HistoryDay *slot = &history->days[slot_index(day)];
    week[i] = slot->day == day ? *slot : (HistoryDay) { .day = day };
  }
}
