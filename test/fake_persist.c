// In-memory replacement for the watch's persistent storage.
#include <pebble.h>

#define FAKE_PERSIST_SLOTS 16

static bool s_exists[FAKE_PERSIST_SLOTS];
static int32_t s_values[FAKE_PERSIST_SLOTS];

void fake_persist_reset(void) {
  memset(s_exists, 0, sizeof(s_exists));
  memset(s_values, 0, sizeof(s_values));
}

bool persist_exists(const uint32_t key) {
  return key < FAKE_PERSIST_SLOTS && s_exists[key];
}

int32_t persist_read_int(const uint32_t key) {
  return persist_exists(key) ? s_values[key] : 0;
}

status_t persist_write_int(const uint32_t key, const int32_t value) {
  if (key >= FAKE_PERSIST_SLOTS) {
    return -1;
  }
  s_exists[key] = true;
  s_values[key] = value;
  return sizeof(int32_t);
}

status_t persist_delete(const uint32_t key) {
  if (key < FAKE_PERSIST_SLOTS) {
    s_exists[key] = false;
  }
  return 0;
}
