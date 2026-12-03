// Minimal stand-in for the Pebble SDK header so the pure logic in src/c
// (combos, settings, session, history, reminder) can be compiled and tested
// on the host.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ARRAY_LENGTH(array) (sizeof((array)) / sizeof((array)[0]))
#define PERSIST_DATA_MAX_LENGTH 256

typedef int32_t status_t;

// The values match the SDK's StatusCode.
#define S_SUCCESS            0
#define E_INVALID_ARGUMENT   -4
#define E_OUT_OF_RESOURCES   -7
#define E_RANGE              -8
#define E_DOES_NOT_EXIST     -9

typedef struct {
  const uint32_t *durations;
  uint32_t num_segments;
} VibePattern;

// Backed by an in-memory store in test/fake_persist.c.
bool persist_exists(const uint32_t key);
int32_t persist_read_int(const uint32_t key);
status_t persist_write_int(const uint32_t key, const int32_t value);
status_t persist_delete(const uint32_t key);
int persist_get_size(const uint32_t key);
int persist_read_data(const uint32_t key, void *buffer, const size_t buffer_size);
int persist_write_data(const uint32_t key, const void *data, const size_t size);

// Backed by a recorder in test/fake_wakeup.c.
typedef int32_t WakeupId;
WakeupId wakeup_schedule(time_t timestamp, int32_t cookie, bool notify_if_missed);
void wakeup_cancel_all(void);
