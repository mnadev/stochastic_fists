#pragma once

#include <pebble.h>

// Shared drawing for the dice-and-gloves look: dots are taps, bars are long buzzes.

typedef enum {
  TILE_IDLE,    // part of the combo, not called yet
  TILE_ACTIVE,  // its buzzes are playing right now
  TILE_CALLED,  // already called
} TileState;

void draw_text(GContext *ctx, const char *text, GFont font, GRect box, GTextAlignment align,
               GColor color);

// A die face showing `pips` dots, or a tile with `bars` long bars for defense.
void draw_die(GContext *ctx, GRect rect, int pips, GColor face, GColor pip);
void draw_bars_tile(GContext *ctx, GRect rect, int bars, GColor face, GColor bar);
void draw_move_tile(GContext *ctx, GRect rect, uint8_t move, TileState state);

// Remaining time as a track around the screen edge: a ring on round watches,
// the border on rectangular ones. It drains clockwise from 12 o'clock.
void draw_progress(GContext *ctx, GRect bounds, int remaining, int total, int thickness,
                   GColor track, GColor fill);

// One dot per round: finished and current rounds are filled.
void draw_round_dots(GContext *ctx, GPoint center, int rounds, int current, GColor done,
                     GColor current_color, GColor todo);

void draw_triangle(GContext *ctx, GPoint a, GPoint b, GPoint c, GColor color);

// Hints drawn next to the physical buttons.
void draw_play_button(GContext *ctx, GPoint center, int radius, GColor circle, GColor glyph);
void draw_help_button(GContext *ctx, GPoint center, int radius, GColor color);
void draw_menu_button(GContext *ctx, GPoint center, int radius, GColor color);

#if defined(PBL_HEALTH)
// A small heart next to a reading like "142 BPM", centered on `center`.
void draw_heart_rate(GContext *ctx, GPoint center, const char *text, bool large, GColor text_color,
                     GColor heart_color);
#endif

// A bell and a rattle, for the guide's non-move signals.
void draw_bell_tile(GContext *ctx, GRect rect, GColor face, GColor glyph);
void draw_flutter_tile(GContext *ctx, GRect rect, GColor face, GColor glyph);

// Where the Up, Select and Down hints go, hugging the right edge of the screen.
GPoint draw_button_hint_point(GRect bounds, ButtonId button);
