#pragma once

#include <pebble.h>

// Fight-night palette: a black ring, glove red, championship gold, and the
// blue corner for rests. Black-and-white watches fall back to black and white,
// with rests inverted so they still look different at a glance.
#define COLOR_BG          GColorBlack
#define COLOR_TEXT        GColorWhite
#define COLOR_RED         PBL_IF_COLOR_ELSE(GColorRed, GColorWhite)
#define COLOR_GOLD        PBL_IF_COLOR_ELSE(GColorChromeYellow, GColorWhite)
#define COLOR_MUTED       PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite)
#define COLOR_DIM         PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack)

#define COLOR_REST_BG     PBL_IF_COLOR_ELSE(GColorCobaltBlue, GColorWhite)
#define COLOR_REST_TRACK  PBL_IF_COLOR_ELSE(GColorDukeBlue, GColorWhite)
#define COLOR_REST_TEXT   PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack)
#define COLOR_REST_MUTED  PBL_IF_COLOR_ELSE(GColorPictonBlue, GColorBlack)
#define COLOR_REST_ACCENT PBL_IF_COLOR_ELSE(GColorChromeYellow, GColorBlack)

// The Pebble Time 2 screen (200x228) gets bigger type.
static inline bool theme_is_large(GRect bounds) {
  return bounds.size.w >= 200;
}

// The original Pebble (aplite) has 24KB for code and memory together, so it
// leaves out the History screen and the phone's timeline pins.
#if defined(PBL_PLATFORM_APLITE)
#define HAS_HISTORY_SCREEN 0
#define HAS_TIMELINE 0
#else
#define HAS_HISTORY_SCREEN 1
#define HAS_TIMELINE 1
#endif
