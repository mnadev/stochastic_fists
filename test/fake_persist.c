// In-memory replacement for the watch's persistent storage.
#include <pebble.h>

#define FAKE_PERSIST_SLOTS 16
#define FAKE_PERSIST_DATA_MAX 256

static bool s_exists[FAKE_PERSIST_SLOTS];
static int32_t s_values[FAKE_PERSIST_SLOTS];
static uint8_t s_data[FAKE_PERSIST_SLOTS][FAKE_PERSIST_DATA_MAX];
static int s_sizes[FAKE_PERSIST_SLOTS];

void fake_persist_reset(void) {
  memset(s_exists, 0, sizeof(s_exists));
  memset(s_values, 0, sizeof(s_values));
  memset(s_data, 0, sizeof(s_data));
  memset(s_sizes, 0, sizeof(s_sizes));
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
  s_sizes[key] = sizeof(int32_t);
  return sizeof(int32_t);
}

status_t persist_delete(const uint32_t key) {
  if (key < FAKE_PERSIST_SLOTS) {
    s_exists[key] = false;
  }
  return 0;
}

int persist_get_size(const uint32_t key) {
  return persist_exists(key) ? s_sizes[key] : E_DOES_NOT_EXIST;
}

int persist_read_data(const uint32_t key, void *buffer, const size_t buffer_size) {
  if (!persist_exists(key)) {
    return E_DOES_NOT_EXIST;
  }
  size_t n = buffer_size < (size_t)s_sizes[key] ? buffer_size : (size_t)s_sizes[key];
  memcpy(buffer, s_data[key], n);
  return (int)n;
}

int persist_write_data(const uint32_t key, const void *data, const size_t size) {
  if (key >= FAKE_PERSIST_SLOTS || size > FAKE_PERSIST_DATA_MAX) {
    return E_INVALID_ARGUMENT;
  }
  s_exists[key] = true;
  memcpy(s_data[key], data, size);
  s_sizes[key] = (int)size;
  return (int)size;
}
