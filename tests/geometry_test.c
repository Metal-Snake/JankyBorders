#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../src/geometry.h"

static bool close_enough(CGFloat a, CGFloat b) {
  return fabs(a - b) < 0.001;
}

static void assert_rect(CGRect actual,
                        CGFloat x,
                        CGFloat y,
                        CGFloat width,
                        CGFloat height) {
  assert(close_enough(actual.origin.x, x));
  assert(close_enough(actual.origin.y, y));
  assert(close_enough(actual.size.width, width));
  assert(close_enough(actual.size.height, height));
}

static void test_selects_display_with_largest_intersection(void) {
  CGRect displays[] = {
    CGRectMake(0, 0, 100, 100),
    CGRectMake(100, 0, 100, 100),
  };
  CGRect selected = border_geometry_select_display(
      CGRectMake(80, 10, 80, 80), displays, 2);
  assert(CGRectEqualToRect(selected, displays[1]));
  assert(CGRectIsNull(border_geometry_select_display(
      CGRectMake(250, 0, 10, 10), displays, 2)));
}

static void test_fullscreen_window_spans_display_width(void) {
  // Frames seen on a 1512 x 982 display with a notch: macOS keeps the strip
  // under the menu bar free, so the fullscreen window starts at y = 33.
  CGRect display = CGRectMake(0, 0, 1512, 982);
  CGRect second = CGRectMake(1512, -200, 2560, 1440);
  assert(border_geometry_spans_display_width(
      CGRectMake(0, 33, 1512, 949), display));
  assert(border_geometry_spans_display_width(
      CGRectMake(1512, -200, 2560, 1440), second));
  // Split View halves and ordinary windows do not span the width.
  assert(!border_geometry_spans_display_width(
      CGRectMake(0, 33, 754, 949), display));
  assert(!border_geometry_spans_display_width(
      CGRectMake(758, 33, 754, 949), display));
  assert(!border_geometry_spans_display_width(
      CGRectMake(20, 34, 1472, 948), display));
  assert(!border_geometry_spans_display_width(
      CGRectMake(0, 33, 1512, 949), CGRectNull));
}

static void test_position_parser_is_exact(void) {
  enum border_position position = BORDER_POSITION_AUTO;
  assert(border_position_parse("inside", &position));
  assert(position == BORDER_POSITION_INSIDE);
  assert(border_position_parse("center", &position));
  assert(position == BORDER_POSITION_CENTER);
  assert(border_position_parse("outside", &position));
  assert(position == BORDER_POSITION_OUTSIDE);
  assert(border_position_parse("legacy", &position));
  assert(position == BORDER_POSITION_LEGACY);
  assert(border_position_parse("auto", &position));
  assert(position == BORDER_POSITION_AUTO);
  assert(!border_position_parse("inner", &position));
  assert(position == BORDER_POSITION_AUTO);
}

static void test_legacy_never_insets_edges(void) {
  // A window flush with the top-left display corner: auto would move the
  // left and top edges inside, legacy keeps the upstream geometry.
  struct border_geometry geometry = border_geometry_calculate(
      CGRectMake(0, 0, 80, 80),
      CGRectMake(0, 0, 100, 100),
      4,
      8,
      BORDER_POSITION_LEGACY);

  assert_rect(geometry.frame, 0, 0, 104, 104);
  assert_rect(geometry.drawing_bounds, 12, 12, 80, 80);
  assert_rect(geometry.path_bounds, 12, 12, 80, 80);
  assert_rect(geometry.clip_bounds, 13, 13, 78, 78);
  assert(geometry.inset_edges == 0);
  assert(!geometry.force_above);
}

static void test_auto_preserves_legacy_geometry_away_from_edges(void) {
  struct border_geometry geometry = border_geometry_calculate(
      CGRectMake(10, 10, 80, 80),
      CGRectMake(0, 0, 100, 100),
      4,
      8,
      BORDER_POSITION_AUTO);

  assert_rect(geometry.frame, 0, 0, 104, 104);
  assert_rect(geometry.drawing_bounds, 12, 12, 80, 80);
  assert_rect(geometry.path_bounds, 12, 12, 80, 80);
  assert_rect(geometry.clip_bounds, 13, 13, 78, 78);
  assert(geometry.inset_edges == 0);
  assert(!geometry.force_above);
}

static void test_auto_insets_each_overflowing_edge(void) {
  struct border_geometry geometry = border_geometry_calculate(
      CGRectMake(0, 0, 100, 100),
      CGRectMake(0, 0, 100, 100),
      4,
      8,
      BORDER_POSITION_AUTO);

  assert_rect(geometry.path_bounds, 14, 14, 96, 96);
  // Drawn above the window: only the inner half of each stroke shows.
  assert_rect(geometry.clip_bounds, 14, 14, 96, 96);
  assert(geometry.inset_edges == (BORDER_INSET_LEFT
                                  | BORDER_INSET_RIGHT
                                  | BORDER_INSET_TOP
                                  | BORDER_INSET_BOTTOM));
  assert(geometry.force_above);

  geometry = border_geometry_calculate(CGRectMake(10, 10, 89, 80),
                                       CGRectMake(0, 0, 100, 100),
                                       4,
                                       8,
                                       BORDER_POSITION_AUTO);
  assert(geometry.inset_edges == BORDER_INSET_RIGHT);
  assert_rect(geometry.path_bounds, 12, 12, 87, 80);
  // The other edges are clipped at the window edge, not 1 pt inside it.
  assert_rect(geometry.clip_bounds, 12, 12, 87, 80);

  geometry = border_geometry_calculate(CGRectMake(1, 10, 80, 80),
                                       CGRectMake(0, 0, 100, 100),
                                       4,
                                       8,
                                       BORDER_POSITION_AUTO);
  assert(geometry.inset_edges == BORDER_INSET_LEFT);

  geometry = border_geometry_calculate(CGRectMake(10, 1, 80, 80),
                                       CGRectMake(0, 0, 100, 100),
                                       4,
                                       8,
                                       BORDER_POSITION_AUTO);
  assert(geometry.inset_edges == BORDER_INSET_TOP);
  // The drawing context is not flipped: the screen top edge is its MaxY
  // side, so the inset shortens the rect at the top, not at the origin.
  assert_rect(geometry.path_bounds, 12, 12, 80, 78);
  assert_rect(geometry.clip_bounds, 12, 12, 80, 78);

  geometry = border_geometry_calculate(CGRectMake(10, 19, 80, 80),
                                       CGRectMake(0, 0, 100, 100),
                                       4,
                                       8,
                                       BORDER_POSITION_AUTO);
  assert(geometry.inset_edges == BORDER_INSET_BOTTOM);
  // The screen bottom edge is the context's MinY side.
  assert_rect(geometry.path_bounds, 12, 14, 80, 78);
  assert_rect(geometry.clip_bounds, 12, 14, 80, 78);

  geometry = border_geometry_calculate(CGRectMake(2, 2, 96, 96),
                                       CGRectMake(0, 0, 100, 100),
                                       4,
                                       8,
                                       BORDER_POSITION_AUTO);
  assert(geometry.inset_edges == 0);
}

static void test_explicit_positions_have_full_width_geometry(void) {
  CGRect window = CGRectMake(10, 10, 80, 80);
  CGRect display = CGRectMake(0, 0, 100, 100);
  struct border_geometry outside = border_geometry_calculate(
      window, display, 4, 8, BORDER_POSITION_OUTSIDE);
  struct border_geometry center = border_geometry_calculate(
      window, display, 4, 8, BORDER_POSITION_CENTER);
  struct border_geometry inside = border_geometry_calculate(
      window, display, 4, 8, BORDER_POSITION_INSIDE);

  assert_rect(outside.path_bounds, 10, 10, 84, 84);
  assert_rect(outside.clip_bounds, 12, 12, 80, 80);
  assert(!outside.force_above);
  assert_rect(center.path_bounds, 12, 12, 80, 80);
  assert_rect(center.clip_bounds, 14, 14, 76, 76);
  assert(!center.force_above);
  assert_rect(inside.path_bounds, 14, 14, 76, 76);
  assert_rect(inside.clip_bounds, 16, 16, 72, 72);
  assert(inside.force_above);
}

static void test_window_radius_keeps_square_windows_square(void) {
  // A square window reports 0: no round clip, no fallback.
  assert(close_enough(border_window_radius(true, 0.0), 0.0));
  assert(close_enough(border_window_inner_radius(0.0), 0.0));
  // Fractional radii are kept.
  assert(close_enough(border_window_radius(true, 16.5), 16.5));
  assert(close_enough(border_window_inner_radius(16.5), 17.5));
  // Nothing usable reported: the upstream fallback.
  assert(close_enough(border_window_radius(false, 0.0), 9.0));
  assert(close_enough(border_window_radius(true, -1.0), 9.0));
  assert(close_enough(border_window_radius(true, NAN), 9.0));
}

static void test_corner_radii_follow_each_inset_edge(void) {
  CGRect outer = CGRectMake(0, 0, 100, 100);
  struct border_corner_radii radii = border_geometry_corner_radii(
      outer,
      CGRectMake(0, 0, 98, 100),
      10);
  assert(close_enough(radii.top_left, 10));
  assert(close_enough(radii.bottom_left, 10));
  assert(close_enough(radii.top_right, 8));
  assert(close_enough(radii.bottom_right, 8));

  radii = border_geometry_corner_radii(outer,
                                       CGRectInset(outer, 2, 2),
                                       10);
  assert(close_enough(radii.top_left, 8));
  assert(close_enough(radii.top_right, 8));
  assert(close_enough(radii.bottom_right, 8));
  assert(close_enough(radii.bottom_left, 8));

  radii = border_geometry_corner_radii(outer,
                                       CGRectMake(1, 1, 95, 98),
                                       10);
  assert(close_enough(radii.top_left, 9));
  assert(close_enough(radii.bottom_left, 9));
  assert(close_enough(radii.top_right, 6));
  assert(close_enough(radii.bottom_right, 6));
}

int main(void) {
  test_position_parser_is_exact();
  test_selects_display_with_largest_intersection();
  test_fullscreen_window_spans_display_width();
  test_auto_preserves_legacy_geometry_away_from_edges();
  test_auto_insets_each_overflowing_edge();
  test_window_radius_keeps_square_windows_square();
  test_legacy_never_insets_edges();
  test_explicit_positions_have_full_width_geometry();
  test_corner_radii_follow_each_inset_edge();
  puts("geometry tests passed");
  return 0;
}
