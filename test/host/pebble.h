// Minimal stand-in for the Pebble SDK header so the pure logic in src/c
// (combos, settings, session) can be compiled and tested on the host.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARRAY_LENGTH(array) (sizeof((array)) / sizeof((array)[0]))

typedef int32_t status_t;

typedef struct {
  const uint32_t *durations;
  uint32_t num_segments;
} VibePattern;

// Backed by an in-memory store in test/fake_persist.c.
bool persist_exists(const uint32_t key);
int32_t persist_read_int(const uint32_t key);
status_t persist_write_int(const uint32_t key, const int32_t value);
status_t persist_delete(const uint32_t key);
