#include "comm.h"
#include "theme.h"

#if HAS_TIMELINE

#define INBOX_SIZE   64
#define OUTBOX_SIZE  128
#define RETRY_MS     3000
#define MAX_RETRIES  3

// What still has to reach the phone; the latest of each kind wins. A finished
// workout goes first, since nothing can rebuild its log pin later.
static bool s_phone_ready;
static bool s_sending;
static bool s_sending_workout;  // which kind is in flight
static bool s_plan_pending;
static bool s_workout_pending;
static int s_retries;
static AppTimer *s_retry_timer;
static CommReadyHandler s_on_ready;

static WorkoutSettings s_plan;
static bool s_plan_trained_today;
static Session s_workout;
static int s_workout_streak;

static void write_plan(DictionaryIterator *iter) {
  dict_write_int32(iter, MESSAGE_KEY_ReminderOn, s_plan.reminder_on);
  dict_write_int32(iter, MESSAGE_KEY_ReminderMinute, s_plan.reminder_min);
  dict_write_int32(iter, MESSAGE_KEY_Rounds, s_plan.rounds);
  dict_write_int32(iter, MESSAGE_KEY_RoundSecs, s_plan.round_secs);
  dict_write_int32(iter, MESSAGE_KEY_RestSecs, s_plan.rest_secs);
  dict_write_int32(iter, MESSAGE_KEY_Level, s_plan.level);
  dict_write_int32(iter, MESSAGE_KEY_TrainedToday, s_plan_trained_today);
}

static void write_workout(DictionaryIterator *iter) {
  dict_write_int32(iter, MESSAGE_KEY_DoneRounds, s_workout.rounds_completed);
  dict_write_int32(iter, MESSAGE_KEY_DoneTotalRounds, s_workout.settings.rounds);
  dict_write_int32(iter, MESSAGE_KEY_DonePunches, s_workout.punches);
  dict_write_int32(iter, MESSAGE_KEY_DoneCompleted, s_workout.completed);
  dict_write_int32(iter, MESSAGE_KEY_DoneAvgBpm, session_avg_heart_rate(&s_workout));
  dict_write_int32(iter, MESSAGE_KEY_Streak, s_workout_streak);
}

static void flush(void) {
  if (!s_phone_ready || s_sending || !(s_plan_pending || s_workout_pending)) {
    return;
  }
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) {
    return;  // the outbox is busy; the sent and failed handlers flush again
  }
  s_sending_workout = s_workout_pending;
  if (s_sending_workout) {
    write_workout(iter);
  } else {
    write_plan(iter);
  }
  if (app_message_outbox_send() == APP_MSG_OK) {
    s_sending = true;
    if (s_sending_workout) {
      s_workout_pending = false;
    } else {
      s_plan_pending = false;
    }
  }
}

static void retry_cb(void *data) {
  s_retry_timer = NULL;
  flush();
}

static void outbox_sent(DictionaryIterator *iter, void *context) {
  s_sending = false;
  s_retries = 0;
  flush();
}

// Put the message back and try again shortly. After a few failures, wait
// until the phone says it is ready again.
static void outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *context) {
  s_sending = false;
  if (s_sending_workout) {
    s_workout_pending = true;
  } else {
    s_plan_pending = true;
  }
  if (++s_retries > MAX_RETRIES) {
    s_phone_ready = false;
  } else if (!s_retry_timer) {
    s_retry_timer = app_timer_register(RETRY_MS, retry_cb, NULL);
  }
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  if (dict_find(iter, MESSAGE_KEY_JsReady)) {
    s_phone_ready = true;
    s_retries = 0;
    if (s_on_ready) {
      s_on_ready();
    }
    flush();
  }
}

void comm_init(CommReadyHandler on_ready) {
  s_on_ready = on_ready;
  app_message_register_inbox_received(inbox_received);
  app_message_register_outbox_sent(outbox_sent);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(INBOX_SIZE, OUTBOX_SIZE);
}

void comm_send_plan(const WorkoutSettings *settings, bool trained_today) {
  s_plan = *settings;
  s_plan_trained_today = trained_today;
  s_plan_pending = true;
  flush();
}

void comm_send_workout(const Session *session, int streak) {
  s_workout = *session;
  s_workout_streak = streak;
  s_workout_pending = true;
  flush();
}

#else

void comm_init(CommReadyHandler on_ready) {}
void comm_send_plan(const WorkoutSettings *settings, bool trained_today) {}
void comm_send_workout(const Session *session, int streak) {}

#endif
