#pragma once
#include <CoreGraphics/CoreGraphics.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum border_position {
  BORDER_POSITION_AUTO,
  BORDER_POSITION_INSIDE,
  BORDER_POSITION_CENTER,
  BORDER_POSITION_OUTSIDE,
  // Upstream geometry: like auto, but edges at the display boundary are
  // never moved inside (they are simply cut off by the screen edge).
  BORDER_POSITION_LEGACY,
};

static inline bool border_position_parse(const char* token,
                                         enum border_position* position) {
  if (strcmp(token, "auto") == 0) {
    *position = BORDER_POSITION_AUTO;
  } else if (strcmp(token, "inside") == 0) {
    *position = BORDER_POSITION_INSIDE;
  } else if (strcmp(token, "center") == 0) {
    *position = BORDER_POSITION_CENTER;
  } else if (strcmp(token, "outside") == 0) {
    *position = BORDER_POSITION_OUTSIDE;
  } else if (strcmp(token, "legacy") == 0) {
    *position = BORDER_POSITION_LEGACY;
  } else {
    return false;
  }
  return true;
}

enum border_inset_edge {
  BORDER_INSET_LEFT   = 1 << 0,
  BORDER_INSET_RIGHT  = 1 << 1,
  BORDER_INSET_TOP    = 1 << 2,
  BORDER_INSET_BOTTOM = 1 << 3,
};

struct border_geometry {
  CGRect frame;
  CGRect drawing_bounds;
  CGRect path_bounds;
  CGRect clip_bounds;
  unsigned int inset_edges;
  bool force_above;
};

struct border_corner_radii {
  CGFloat top_left;
  CGFloat top_right;
  CGFloat bottom_right;
  CGFloat bottom_left;
};

static inline CGFloat border_geometry_corner_radius(CGFloat base_radius,
                                                     CGFloat horizontal_inset,
                                                     CGFloat vertical_inset) {
  CGFloat inset = horizontal_inset > vertical_inset
                  ? horizontal_inset
                  : vertical_inset;
  CGFloat radius = base_radius - inset;
  return radius > 0.0 ? radius : 0.0;
}

static inline struct border_corner_radii border_geometry_corner_radii(
    CGRect outer,
    CGRect inner,
    CGFloat base_radius) {
  CGFloat left = CGRectGetMinX(inner) - CGRectGetMinX(outer);
  CGFloat right = CGRectGetMaxX(outer) - CGRectGetMaxX(inner);
  CGFloat top = CGRectGetMinY(inner) - CGRectGetMinY(outer);
  CGFloat bottom = CGRectGetMaxY(outer) - CGRectGetMaxY(inner);

  return (struct border_corner_radii) {
    .top_left = border_geometry_corner_radius(base_radius, left, top),
    .top_right = border_geometry_corner_radius(base_radius, right, top),
    .bottom_right = border_geometry_corner_radius(base_radius, right, bottom),
    .bottom_left = border_geometry_corner_radius(base_radius, left, bottom),
  };
}

// Whether the window spans the full width of its display, as a window in
// native fullscreen does. The height is not compared: on a display with a
// notch macOS keeps the strip under the menu bar free, so the window starts
// below it. Split View windows share the width and do not span it.
static inline bool border_geometry_spans_display_width(CGRect window_frame,
                                                       CGRect display_frame) {
  if (CGRectIsNull(display_frame) || CGRectIsEmpty(display_frame)) {
    return false;
  }
  return window_frame.origin.x <= display_frame.origin.x + 1.0
         && CGRectGetMaxX(window_frame) >= CGRectGetMaxX(display_frame) - 1.0;
}

static inline double border_geometry_intersection_area(CGRect first_rect,
                                                       CGRect second_rect) {
  CGRect intersection = CGRectIntersection(first_rect, second_rect);
  if (CGRectIsNull(intersection) || CGRectIsEmpty(intersection)) return 0.0;
  return intersection.size.width * intersection.size.height;
}

static inline CGRect border_geometry_select_display(CGRect window_frame,
                                                     const CGRect* displays,
                                                     size_t display_count) {
  CGRect selected = CGRectNull;
  double selected_area = 0.0;

  for (size_t i = 0; i < display_count; ++i) {
    double area = border_geometry_intersection_area(window_frame, displays[i]);
    if (area > selected_area) {
      selected = displays[i];
      selected_area = area;
    }
  }

  return selected;
}

// The window server reports no corner radius for some windows; upstream
// JankyBorders used 9 pt for them, the radius of windows before macOS 26.
#define BORDER_FALLBACK_WINDOW_RADIUS 9.0

// The corner radius to draw for a window: what the window server reports,
// including 0 for square windows (a round clip would leave gaps at their
// corners), or the fallback when it reports nothing usable.
static inline CGFloat border_window_radius(bool reported, double radius) {
  if (!reported || radius < 0.0 || radius != radius) {
    return BORDER_FALLBACK_WINDOW_RADIUS;
  }
  return radius;
}

// The radius of the clip inside the border: one point larger than the window
// radius so no window pixel at the corner shows through, but 0 for a square
// window.
static inline CGFloat border_window_inner_radius(CGFloat radius) {
  return radius > 0.0 ? radius + 1.0 : 0.0;
}

// Insets each side of rect; min_y and max_y name the sides by coordinate,
// not by "top" or "bottom", which depend on whether y grows up or down.
static inline CGRect border_geometry_inset_edges(CGRect rect,
                                                  CGFloat left,
                                                  CGFloat right,
                                                  CGFloat min_y,
                                                  CGFloat max_y) {
  rect.origin.x += left;
  rect.origin.y += min_y;
  rect.size.width -= left + right;
  rect.size.height -= min_y + max_y;
  return rect;
}

static inline struct border_geometry border_geometry_calculate(
    CGRect window_frame,
    CGRect display_frame,
    CGFloat border_width,
    CGFloat padding,
    enum border_position position) {
  CGFloat margin = border_width + padding;
  CGFloat half_width = border_width / 2.0;
  struct border_geometry geometry = { 0 };

  geometry.frame = CGRectInset(window_frame, -margin, -margin);
  geometry.drawing_bounds = (CGRect) {
    .origin = { margin, margin },
    .size = window_frame.size,
  };
  geometry.path_bounds = geometry.drawing_bounds;
  geometry.clip_bounds = CGRectInset(geometry.drawing_bounds, 1.0, 1.0);

  if (position == BORDER_POSITION_OUTSIDE) {
    geometry.path_bounds = CGRectInset(geometry.drawing_bounds,
                                       -half_width,
                                       -half_width);
    geometry.clip_bounds = geometry.drawing_bounds;
  } else if (position == BORDER_POSITION_CENTER) {
    geometry.clip_bounds = CGRectInset(geometry.drawing_bounds,
                                       half_width,
                                       half_width);
  } else if (position == BORDER_POSITION_INSIDE) {
    geometry.path_bounds = CGRectInset(geometry.drawing_bounds,
                                       half_width,
                                       half_width);
    geometry.clip_bounds = CGRectInset(geometry.drawing_bounds,
                                       border_width,
                                       border_width);
    geometry.force_above = true;
  } else if (position == BORDER_POSITION_AUTO
             && !CGRectIsNull(display_frame)
             && !CGRectIsEmpty(display_frame)) {
    // window_frame and display_frame use screen coordinates (y grows down).
    if (CGRectGetMinX(window_frame) - half_width
        < CGRectGetMinX(display_frame)) {
      geometry.inset_edges |= BORDER_INSET_LEFT;
    }
    if (CGRectGetMaxX(window_frame) + half_width
        > CGRectGetMaxX(display_frame)) {
      geometry.inset_edges |= BORDER_INSET_RIGHT;
    }
    if (CGRectGetMinY(window_frame) - half_width
        < CGRectGetMinY(display_frame)) {
      geometry.inset_edges |= BORDER_INSET_TOP;
    }
    if (CGRectGetMaxY(window_frame) + half_width
        > CGRectGetMaxY(display_frame)) {
      geometry.inset_edges |= BORDER_INSET_BOTTOM;
    }

    if (geometry.inset_edges != 0) {
      // The border is then drawn above the window, so every edge must show
      // the same half width that order=below shows away from the screen
      // edge: a moved edge shows the inner half of a stroke moved fully
      // inside the window, every other edge is clipped at the window edge
      // (the usual 1 pt clip margin would show above the window).
      CGFloat left = geometry.inset_edges & BORDER_INSET_LEFT
                     ? half_width : 0.0;
      CGFloat right = geometry.inset_edges & BORDER_INSET_RIGHT
                      ? half_width : 0.0;
      CGFloat screen_top = geometry.inset_edges & BORDER_INSET_TOP
                           ? half_width : 0.0;
      CGFloat screen_bottom = geometry.inset_edges & BORDER_INSET_BOTTOM
                              ? half_width : 0.0;

      // The border window's drawing context is not flipped (y grows up),
      // so the screen top is its MaxY side and the screen bottom its MinY
      // side.
      geometry.path_bounds = border_geometry_inset_edges(
          geometry.drawing_bounds, left, right, screen_bottom, screen_top);
      geometry.clip_bounds = geometry.path_bounds;
      geometry.force_above = true;
    }
  }

  geometry.frame.origin = CGPointZero;
  return geometry;
}
