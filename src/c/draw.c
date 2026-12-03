#include "draw.h"
#include "combos.h"
#include "theme.h"

void draw_text(GContext *ctx, const char *text, GFont font, GRect box, GTextAlignment align,
               GColor color) {
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeTrailingEllipsis, align, NULL);
}

void draw_die(GContext *ctx, GRect rect, int pips, GColor face, GColor pip) {
  const int s = rect.size.w;
  graphics_context_set_fill_color(ctx, face);
  graphics_fill_rect(ctx, rect, s / 5, GCornersAll);

  // Pip centers sit a quarter in from each edge, mirrored so the face stays symmetric.
  const int lo = s / 4;
  const int hi = s - 1 - lo;
  const int mid = (s - 1) / 2;
  GPoint points[6];
  int n = 0;
  if (pips >= 4) {
    points[n++] = GPoint(lo, lo);
    points[n++] = GPoint(hi, lo);
    points[n++] = GPoint(lo, hi);
    points[n++] = GPoint(hi, hi);
  } else if (pips >= 2) {
    points[n++] = GPoint(lo, lo);
    points[n++] = GPoint(hi, hi);
  }
  if (pips == 6) {
    points[n++] = GPoint(lo, mid);
    points[n++] = GPoint(hi, mid);
  }
  if (pips % 2 == 1) {
    points[n++] = GPoint(mid, mid);
  }

  // Six pips stack three high, so they shrink to keep a gap between them.
  int radius = (s + 4) / 10;
  if (pips == 6 && 2 * radius + 2 > mid - lo) {
    radius = (mid - lo - 2) / 2;
  }
  graphics_context_set_fill_color(ctx, pip);
  for (int i = 0; i < n; i++) {
    graphics_fill_circle(ctx, GPoint(rect.origin.x + points[i].x, rect.origin.y + points[i].y),
                         radius);
  }
}

void draw_bars_tile(GContext *ctx, GRect rect, int bars, GColor face, GColor bar) {
  const int s = rect.size.w;
  graphics_context_set_fill_color(ctx, face);
  graphics_fill_rect(ctx, rect, s / 5, GCornersAll);

  const int bar_w = s * 3 / 5;
  const int bar_h = s / 7 < 3 ? 3 : s / 7;
  const int x = rect.origin.x + (s - bar_w) / 2;
  const int y = rect.origin.y + (s - bar_h) / 2;
  const int spread = bars > 1 ? s / 6 : 0;
  graphics_context_set_fill_color(ctx, bar);
  graphics_fill_rect(ctx, GRect(x, y - spread, bar_w, bar_h), bar_h / 2, GCornersAll);
  if (bars > 1) {
    graphics_fill_rect(ctx, GRect(x, y + spread, bar_w, bar_h), bar_h / 2, GCornersAll);
  }
}

void draw_move_tile(GContext *ctx, GRect rect, uint8_t move, TileState state) {
  const bool punch = move_is_punch(move);
#if defined(PBL_COLOR)
  // Unlit dice are dark; a punch lights up red like a casino die, defense gold.
  GColor face = GColorDarkGray;
  GColor mark = GColorLightGray;
  if (state == TILE_ACTIVE) {
    face = punch ? GColorRed : GColorChromeYellow;
    mark = punch ? GColorWhite : GColorBlack;
  } else if (state == TILE_CALLED) {
    face = GColorWhite;
    mark = GColorBlack;
  }
#else
  // Unlit tiles are outlines; lit ones are solid.
  GColor face = state == TILE_IDLE ? GColorBlack : GColorWhite;
  GColor mark = state == TILE_IDLE ? GColorWhite : GColorBlack;
#endif
  if (state == TILE_ACTIVE) {
    rect = grect_inset(rect, GEdgeInsets(-2));  // pop out while it buzzes
  }

  if (punch) {
    draw_die(ctx, rect, move, face, mark);
  } else {
    draw_bars_tile(ctx, rect, move == MOVE_ROLL ? 2 : 1, face, mark);
  }

#if !defined(PBL_COLOR)
  if (state == TILE_IDLE) {
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_draw_round_rect(ctx, rect, rect.size.w / 5);
  }
#endif
}

#if defined(PBL_ROUND)
void draw_progress(GContext *ctx, GRect bounds, int remaining, int total, int thickness,
                   GColor track, GColor fill) {
  graphics_context_set_fill_color(ctx, track);
  graphics_fill_radial(ctx, bounds, GOvalScaleModeFitCircle, thickness, 0, TRIG_MAX_ANGLE);
  if (total <= 0 || remaining <= 0) {
    return;
  }
  const int32_t start = TRIG_MAX_ANGLE * (total - remaining) / total;
  graphics_context_set_fill_color(ctx, fill);
  graphics_fill_radial(ctx, bounds, GOvalScaleModeFitCircle, thickness, start, TRIG_MAX_ANGLE);
}
#else
// Fills part of the screen border, measured as one path that runs clockwise
// from top center: top right, right side, bottom, left side, top left.
static void fill_border(GContext *ctx, GRect bounds, int thickness, int from, int to) {
  const int w = bounds.size.w;
  const int h = bounds.size.h;
  const int cx = w / 2;
  const int t = thickness;
  const int lengths[] = { w - cx, h, w, h, cx };
  int start = 0;
  for (int side = 0; side < 5; side++) {
    int a = from - start < 0 ? 0 : from - start;
    int z = to - start > lengths[side] ? lengths[side] : to - start;
    if (z > a) {
      GRect r;
      switch (side) {
        case 0:  r = GRect(cx + a, 0, z - a, t); break;
        case 1:  r = GRect(w - t, a, t, z - a); break;
        case 2:  r = GRect(w - z, h - t, z - a, t); break;
        case 3:  r = GRect(0, h - z, t, z - a); break;
        default: r = GRect(a, 0, z - a, t); break;
      }
      r.origin.x += bounds.origin.x;
      r.origin.y += bounds.origin.y;
      graphics_fill_rect(ctx, r, 0, GCornerNone);
    }
    start += lengths[side];
  }
}

void draw_progress(GContext *ctx, GRect bounds, int remaining, int total, int thickness,
                   GColor track, GColor fill) {
  const int perimeter = 2 * (bounds.size.w + bounds.size.h);
  graphics_context_set_fill_color(ctx, track);
  fill_border(ctx, bounds, thickness, 0, perimeter);
  if (total <= 0 || remaining <= 0) {
    return;
  }
  graphics_context_set_fill_color(ctx, fill);
  fill_border(ctx, bounds, thickness, perimeter * (total - remaining) / total, perimeter);
}
#endif

void draw_round_dots(GContext *ctx, GPoint center, int rounds, int current, GColor done,
                     GColor current_color, GColor todo) {
  const bool many = rounds > 8;
  const int radius = many ? 2 : 3;
  const int pitch = radius * 2 + (many ? 3 : 5);
  int x = center.x - pitch * (rounds - 1) / 2;
  for (int round = 1; round <= rounds; round++, x += pitch) {
    const GPoint p = GPoint(x, center.y);
    if (round > current) {
      graphics_context_set_stroke_color(ctx, todo);
      graphics_draw_circle(ctx, p, radius);
    } else {
      graphics_context_set_fill_color(ctx, round == current ? current_color : done);
      graphics_fill_circle(ctx, p, radius);
    }
  }
}

void draw_triangle(GContext *ctx, GPoint a, GPoint b, GPoint c, GColor color) {
  GPoint points[] = { a, b, c };
  GPath path = { .num_points = ARRAY_LENGTH(points), .points = points };
  graphics_context_set_fill_color(ctx, color);
  gpath_draw_filled(ctx, &path);
}

void draw_play_button(GContext *ctx, GPoint center, int radius, GColor circle, GColor glyph) {
  graphics_context_set_fill_color(ctx, circle);
  graphics_fill_circle(ctx, center, radius);
  // A right-pointing triangle, centered on its centroid so it looks centered.
  const int half = radius * 5 / 9;
  const int width = half * 7 / 4;
  const int x = center.x - width / 3;
  draw_triangle(ctx, GPoint(x, center.y - half), GPoint(x, center.y + half),
                GPoint(x + width, center.y), glyph);
}

void draw_help_button(GContext *ctx, GPoint center, int radius, GColor color) {
  graphics_context_set_stroke_color(ctx, color);
  graphics_draw_circle(ctx, center, radius);
  draw_text(ctx, "?", fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
            GRect(center.x - radius, center.y - 10, radius * 2 + 1, 16), GTextAlignmentCenter,
            color);
}

void draw_menu_button(GContext *ctx, GPoint center, int radius, GColor color) {
  graphics_context_set_fill_color(ctx, color);
  const int w = radius + 3;
  for (int i = -1; i <= 1; i++) {
    graphics_fill_rect(ctx, GRect(center.x - w / 2, center.y + i * 4 - 1, w, 2), 0, GCornerNone);
  }
}

#if defined(PBL_HEALTH)
void draw_heart_rate(GContext *ctx, GPoint center, const char *text, bool large, GColor text_color,
                     GColor heart_color) {
  GFont font = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
  const GSize text_size = graphics_text_layout_get_content_size(
      text, font, GRect(0, 0, 200, 30), GTextOverflowModeWordWrap, GTextAlignmentLeft);
  const int lobe = large ? 3 : 2;
  const int heart_w = 4 * lobe + 1;
  const int x = center.x - (heart_w + 4 + text_size.w) / 2;
  const int y = center.y - 1;

  // Two round lobes over a point.
  graphics_context_set_fill_color(ctx, heart_color);
  graphics_fill_circle(ctx, GPoint(x + lobe, y - lobe / 2), lobe);
  graphics_fill_circle(ctx, GPoint(x + 3 * lobe + 1, y - lobe / 2), lobe);
  draw_triangle(ctx, GPoint(x - 1, y), GPoint(x + heart_w, y), GPoint(x + 2 * lobe, y + 2 * lobe + 2),
                heart_color);

  draw_text(ctx, text, font, GRect(x + heart_w + 4, center.y - (large ? 12 : 10), text_size.w + 4, 24),
            GTextAlignmentLeft, text_color);
}
#endif

void draw_bell_tile(GContext *ctx, GRect rect, GColor face, GColor glyph) {
  const int s = rect.size.w;
  const int cx = rect.origin.x + s / 2;
  const int top = rect.origin.y + s / 5;
  const int dome = s / 4;
  graphics_context_set_fill_color(ctx, face);
  graphics_fill_rect(ctx, rect, s / 5, GCornersAll);
  graphics_context_set_fill_color(ctx, glyph);
  graphics_fill_circle(ctx, GPoint(cx, top + dome), dome);
  graphics_fill_rect(ctx, GRect(cx - dome, top + dome, dome * 2 + 1, s / 4), 0, GCornerNone);
  graphics_fill_rect(ctx, GRect(cx - dome - 3, top + dome + s / 4, dome * 2 + 7, 3), 1,
                     GCornersAll);
  graphics_fill_circle(ctx, GPoint(cx, top + dome + s / 4 + 5), 2);
}

void draw_flutter_tile(GContext *ctx, GRect rect, GColor face, GColor glyph) {
  const int s = rect.size.w;
  graphics_context_set_fill_color(ctx, face);
  graphics_fill_rect(ctx, rect, s / 5, GCornersAll);
  graphics_context_set_stroke_color(ctx, glyph);
  graphics_context_set_stroke_width(ctx, 2);
  const int left = rect.origin.x + s / 6;
  const int step = (s - 2 * (s / 6)) / 6;
  const int mid = rect.origin.y + s / 2;
  const int amp = s / 6;
  for (int i = 0; i < 6; i++) {
    graphics_draw_line(ctx, GPoint(left + i * step, mid + (i % 2 ? amp : -amp)),
                       GPoint(left + (i + 1) * step, mid + (i % 2 ? -amp : amp)));
  }
  graphics_context_set_stroke_width(ctx, 1);
}

GPoint draw_button_hint_point(GRect bounds, ButtonId button) {
  const int dir = button == BUTTON_ID_UP ? -1 : (button == BUTTON_ID_DOWN ? 1 : 0);
#if defined(PBL_ROUND)
  // Pebble angles start at 12 o'clock; the buttons sit around 3 o'clock.
  const int32_t angle = TRIG_MAX_ANGLE / 4 + dir * TRIG_MAX_ANGLE * 40 / 360;
  return gpoint_from_polar(grect_inset(bounds, GEdgeInsets(16)), GOvalScaleModeFitCircle, angle);
#else
  return GPoint(bounds.origin.x + bounds.size.w - 11,
                bounds.origin.y + bounds.size.h / 2 + dir * bounds.size.h * 3 / 10);
#endif
}
