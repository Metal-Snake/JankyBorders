#include "border.h"
#include "hashtable.h"
#include "misc/extern.h"
#include "windows.h"
#include <math.h>
#include <pthread.h>
#include <time.h>

extern struct settings g_settings;

static uint32_t border_interpolate_color(uint32_t first,
                                         uint32_t second,
                                         unsigned int numerator) {
  const unsigned int denominator = 4;
  uint32_t result = 0;
  for (unsigned int shift = 0; shift < 32; shift += 8) {
    unsigned int first_channel = (first >> shift) & 0xffu;
    unsigned int second_channel = (second >> shift) & 0xffu;
    unsigned int value = (first_channel * (denominator - numerator)
                          + second_channel * numerator
                          + denominator / 2u) / denominator;
    result |= value << shift;
  }
  return result;
}

struct settings* border_get_settings(struct border* border) {
  assert(pthread_main_np() != 0);
  // apply-to for this window, then a rule for its application, then the
  // settings for all windows.
  if (border->flashing) return &border->flash_settings;
  if (border->setting_override.enabled) return &border->setting_override;
  if (border->app_rule_enabled) return &border->app_settings;
  return &g_settings;
}

static void border_fill_adaptive_colors(
    uint32_t colors[ADAPTIVE_COLOR_SIDE_COUNT],
    uint32_t color) {
  for (size_t side = 0; side < ADAPTIVE_COLOR_SIDE_COUNT; ++side) {
    colors[side] = color;
  }
}

static bool border_focus_cache_is_uniform(
    const struct adaptive_color_cache* cache) {
  return adaptive_color_uniform_cache_color(&ADAPTIVE_COLOR_PALETTE_FOCUS,
                                             cache,
                                             NULL);
}

void border_adaptive_fallback_colors(
    struct border* border,
    uint32_t colors[ADAPTIVE_COLOR_SIDE_COUNT]) {
  if (!border || !colors) return;
  struct color_style* style = &border_get_settings(border)->active_window;
  if (style->stype == COLOR_STYLE_SOLID) {
    if (g_settings.adaptive_color == ADAPTIVE_COLOR_MODE_FOCUS) {
      border_fill_adaptive_colors(colors, style->colors[0]);
      return;
    }
    memcpy(colors, style->colors, sizeof(style->colors));
    return;
  }

  if (g_settings.adaptive_color == ADAPTIVE_COLOR_MODE_FOCUS) {
    border_fill_adaptive_colors(
        colors,
        border_interpolate_color(style->gradient.color1,
                                 style->gradient.color2,
                                 2));
    return;
  }

  // How far along the gradient each edge lies, in quarters.
  unsigned int amounts[ADAPTIVE_COLOR_SIDE_COUNT];
  if (style->gradient.direction == T_TO_B) {
    amounts[ADAPTIVE_COLOR_SIDE_TOP] = 0;
    amounts[ADAPTIVE_COLOR_SIDE_RIGHT] = 2;
    amounts[ADAPTIVE_COLOR_SIDE_BOTTOM] = 4;
    amounts[ADAPTIVE_COLOR_SIDE_LEFT] = 2;
  } else if (style->gradient.direction == L_TO_R) {
    amounts[ADAPTIVE_COLOR_SIDE_TOP] = 2;
    amounts[ADAPTIVE_COLOR_SIDE_RIGHT] = 4;
    amounts[ADAPTIVE_COLOR_SIDE_BOTTOM] = 2;
    amounts[ADAPTIVE_COLOR_SIDE_LEFT] = 0;
  } else if (style->gradient.direction == TL_TO_BR) {
    amounts[ADAPTIVE_COLOR_SIDE_TOP] = 1;
    amounts[ADAPTIVE_COLOR_SIDE_RIGHT] = 3;
    amounts[ADAPTIVE_COLOR_SIDE_BOTTOM] = 3;
    amounts[ADAPTIVE_COLOR_SIDE_LEFT] = 1;
  } else {
    amounts[ADAPTIVE_COLOR_SIDE_TOP] = 1;
    amounts[ADAPTIVE_COLOR_SIDE_RIGHT] = 1;
    amounts[ADAPTIVE_COLOR_SIDE_BOTTOM] = 3;
    amounts[ADAPTIVE_COLOR_SIDE_LEFT] = 3;
  }
  for (size_t side = 0; side < ADAPTIVE_COLOR_SIDE_COUNT; ++side) {
    colors[side] = border_interpolate_color(style->gradient.color1,
                                             style->gradient.color2,
                                             amounts[side]);
  }
}

static void border_destroy_window(struct border* border) {
  if (border->context) CGContextRelease(border->context);
  if (border->wid) SLSReleaseWindow(border->cid, border->wid);
  border->wid = 0;
  border->context = NULL;
}

static bool border_check_too_small(struct border* border, CGRect window_frame) {
  CGRect smallest_rect = CGRectInset(window_frame, 1.0, 1.0);
  if (smallest_rect.size.width < 2.f * border->inner_radius
      || smallest_rect.size.height < 2.f * border->inner_radius) {
    return true;
  }
  return false;
}

static CGRect border_display_frame(CGRect window_frame) {
  enum { BORDER_MAX_ACTIVE_DISPLAYS = 32 };
  CGDirectDisplayID display_ids[BORDER_MAX_ACTIVE_DISPLAYS];
  uint32_t display_count = 0;
  if (CGGetActiveDisplayList(BORDER_MAX_ACTIVE_DISPLAYS,
                             display_ids,
                             &display_count) != kCGErrorSuccess
      || display_count == 0) {
    return CGRectNull;
  }

  CGRect display_frames[BORDER_MAX_ACTIVE_DISPLAYS];
  for (uint32_t i = 0; i < display_count; ++i) {
    display_frames[i] = CGDisplayBounds(display_ids[i]);
  }

  return border_geometry_select_display(window_frame,
                                        display_frames,
                                        display_count);
}

static bool border_calculate_bounds(struct border* border, CGRect* frame, struct settings* settings) {
  CGRect window_frame = CGRectNull;
  if (border->is_proxy) window_frame = border->target_bounds;
  else if (SLSGetWindowBounds(border->cid,
                              border->target_wid,
                              &window_frame) != kCGErrorSuccess) {
    return false;
  }
  if (!isfinite(window_frame.origin.x)
      || !isfinite(window_frame.origin.y)
      || !isfinite(window_frame.size.width)
      || !isfinite(window_frame.size.height)
      || window_frame.size.width <= 0.0
      || window_frame.size.height <= 0.0) {
    return false;
  }

  border->target_bounds = window_frame;
  // A window in native fullscreen gets no border; windows in Split View,
  // which share a fullscreen Space, keep theirs.
  border->fullscreen = !border->is_proxy
                       && space_is_fullscreen(border->cid, border->sid)
                       && border_geometry_spans_display_width(
                              window_frame,
                              border_display_frame(window_frame));
  if (border->fullscreen) {
    border_hide(border);
    return false;
  }

  CGRect display_frame = settings->border_position == BORDER_POSITION_AUTO
                         ? border_display_frame(window_frame)
                         : CGRectNull;
  struct border_geometry geometry = border_geometry_calculate(
      window_frame,
      display_frame,
      settings->border_width,
      BORDER_PADDING,
      settings->border_position);

  border->too_small = border_check_too_small(border, window_frame)
                      || CGRectIsEmpty(geometry.path_bounds)
                      || CGRectIsEmpty(geometry.clip_bounds);
  if (border->too_small) {
    border_hide(border);
    return false;
  }

  int effective_order = geometry.force_above
                        ? BORDER_ORDER_ABOVE
                        : settings->border_order;
  if (!CGRectEqualToRect(border->drawing_bounds, geometry.drawing_bounds)
      || !CGRectEqualToRect(border->path_bounds, geometry.path_bounds)
      || !CGRectEqualToRect(border->clip_bounds, geometry.clip_bounds)
      || border->effective_order != effective_order) {
    border->needs_redraw = true;
  }

  CGFloat margin = settings->border_width + BORDER_PADDING;
  border->origin = (CGPoint) {
    window_frame.origin.x - margin,
    window_frame.origin.y - margin,
  };
  border->drawing_bounds = geometry.drawing_bounds;
  border->path_bounds = geometry.path_bounds;
  border->clip_bounds = geometry.clip_bounds;
  border->inset_edges = geometry.inset_edges;
  border->effective_order = effective_order;
  *frame = geometry.frame;

  return true;
}

static bool border_corner_radii_are_uniform(struct border_corner_radii radii) {
  return radii.top_left == radii.top_right
         && radii.top_left == radii.bottom_right
         && radii.top_left == radii.bottom_left;
}

static bool border_add_rounded_rect(CGMutablePathRef path,
                                    CGRect rect,
                                    struct border_corner_radii radii) {
  if (!path) return false;
  if (border_corner_radii_are_uniform(radii)) {
    CGPathAddRoundedRect(path,
                         NULL,
                         rect,
                         radii.top_left,
                         radii.top_left);
    return true;
  }

  CGFloat min_x = CGRectGetMinX(rect);
  CGFloat max_x = CGRectGetMaxX(rect);
  CGFloat min_y = CGRectGetMinY(rect);
  CGFloat max_y = CGRectGetMaxY(rect);

  CGPathMoveToPoint(path, NULL, min_x + radii.top_left, min_y);
  CGPathAddLineToPoint(path, NULL, max_x - radii.top_right, min_y);
  CGPathAddArcToPoint(path,
                      NULL,
                      max_x,
                      min_y,
                      max_x,
                      min_y + radii.top_right,
                      radii.top_right);
  CGPathAddLineToPoint(path, NULL, max_x, max_y - radii.bottom_right);
  CGPathAddArcToPoint(path,
                      NULL,
                      max_x,
                      max_y,
                      max_x - radii.bottom_right,
                      max_y,
                      radii.bottom_right);
  CGPathAddLineToPoint(path, NULL, min_x + radii.bottom_left, max_y);
  CGPathAddArcToPoint(path,
                      NULL,
                      min_x,
                      max_y,
                      min_x,
                      max_y - radii.bottom_left,
                      radii.bottom_left);
  CGPathAddLineToPoint(path, NULL, min_x, min_y + radii.top_left);
  CGPathAddArcToPoint(path,
                      NULL,
                      min_x,
                      min_y,
                      min_x + radii.top_left,
                      min_y,
                      radii.top_left);
  CGPathCloseSubpath(path);
  return true;
}

static bool border_draw_gradient_glow(CGContextRef context,
                                      const struct gradient* gradient,
                                      CGPathRef path,
                                      float blur_radius,
                                      bool fill) {
  if (!context || !gradient || !path) return false;

  float a, r, g, b;
  gradient_mix(gradient, &a, &r, &g, &b);
  CGColorRef glow_color = CGColorCreateGenericRGB(r, g, b, a);

  CGContextSaveGState(context);
  if (glow_color) {
    CGContextSetShadowWithColor(context, CGSizeZero, blur_radius, glow_color);
    CGColorRelease(glow_color);
  }
  CGContextSetRGBFillColor(context, 1.0f, 1.0f, 1.0f, 1.0f);
  CGContextSetRGBStrokeColor(context, 1.0f, 1.0f, 1.0f, 1.0f);
  CGContextAddPath(context, path);
  if (fill) CGContextFillPath(context);
  else CGContextStrokePath(context);

  CGContextSetShadowWithColor(context, CGSizeZero, 0, NULL);
  CGContextSetBlendMode(context, kCGBlendModeDestinationOut);
  CGContextAddPath(context, path);
  if (fill) CGContextFillPath(context);
  else CGContextStrokePath(context);
  CGContextRestoreGState(context);
  return true;
}

static bool border_draw_gradient_path(CGContextRef context,
                                      CGGradientRef gradient,
                                      CGPoint direction[2],
                                      CGPathRef path,
                                      bool fill) {
  if (!context || !gradient || !direction || !path) return false;
  CGContextAddPath(context, path);
  if (!fill) CGContextReplacePathWithStrokedPath(context);
  CGContextClip(context);
  CGContextDrawLinearGradient(context,
                              gradient,
                              direction[0],
                              direction[1],
                              0);
  return true;
}

// window_frozen: border_update_internal froze the window before drawing;
// only then is it thawed here, so freeze and thaw stay paired.
static bool border_draw(struct border* border,
                        CGRect frame,
                        struct settings* settings,
                        bool window_frozen) {
  CGContextSaveGState(border->context);
  border->needs_redraw = false;
  struct color_style color_style = border->focused
                                   ? settings->active_window
                                   : settings->inactive_window;
  bool focus_mode = g_settings.adaptive_color == ADAPTIVE_COLOR_MODE_FOCUS;
  bool adaptive_cache_valid = focus_mode
                              ? border_focus_cache_is_uniform(
                                    &border->adaptive_color_cache)
                              : border->adaptive_color_cache.valid_mask != 0;
  if (border->focused
      && adaptive_color_mode_is_enabled(g_settings.adaptive_color)
      && (adaptive_cache_valid || focus_mode)) {
    uint32_t fallback[ADAPTIVE_COLOR_SIDE_COUNT];
    border_adaptive_fallback_colors(border, fallback);
    color_style.stype = COLOR_STYLE_SOLID;
    color_style.glow = false;
    for (size_t side = 0; side < ADAPTIVE_COLOR_SIDE_COUNT; ++side) {
      uint8_t side_mask = ADAPTIVE_COLOR_SIDE_MASK(side);
      color_style.colors[side] = adaptive_cache_valid
                                 && (border->adaptive_color_cache.valid_mask
                                     & side_mask)
                                 ? border->adaptive_color_cache.colors[side]
                                 : fallback[side];
    }
  }
  const uint32_t* colors = color_style.stype == COLOR_STYLE_SOLID
                           ? color_style.colors
                           : NULL;

  CGGradientRef gradient = NULL;
  CGMutablePathRef inner_clip_path = NULL;
  CGPathRef border_path = NULL;
  CGPoint gradient_dir[2] = { 0 };
  if (color_style.stype == COLOR_STYLE_GRADIENT) {
    CGAffineTransform trans = CGAffineTransformMakeScale(frame.size.width,
                                                         frame.size.height);
    gradient = drawing_create_gradient(&color_style.gradient,
                                       trans,
                                       gradient_dir          );
    if (!gradient) {
      uint32_t fallback_color = color_style.gradient.color1;
      color_style.stype = COLOR_STYLE_SOLID;
      for (int side = 0; side < BORDER_SIDE_COUNT; ++side) {
        color_style.colors[side] = fallback_color;
      }
      colors = color_style.colors;
      drawing_set_stroke_and_fill(border->context,
                                  fallback_color,
                                  false         );
    }
  }

  CGContextSetLineWidth(border->context, settings->border_width);
  CGContextClearRect(border->context, frame);

  CGRect path_rect = border->path_bounds;
  inner_clip_path = CGPathCreateMutable();
  if (!inner_clip_path) goto draw_failed;
  // The inner clip decides what stays transparent inside the border. A
  // square clip leaves the gaps between the rounded window corners and the
  // square border empty; with corner_fill the clip follows the rounded
  // window shape like the round styles, so those gaps are painted too.
  if (settings->border_style == BORDER_STYLE_SQUARE && !settings->corner_fill) {
    CGPathAddRect(inner_clip_path, NULL, border->clip_bounds);
  } else {
    struct border_corner_radii clip_radii;
    // auto without moved edges and legacy share the upstream clip shape.
    if ((settings->border_position == BORDER_POSITION_AUTO
         || settings->border_position == BORDER_POSITION_LEGACY)
        && border->inset_edges == 0) {
      clip_radii = (struct border_corner_radii) {
        border->inner_radius,
        border->inner_radius,
        border->inner_radius,
        border->inner_radius,
      };
    } else {
      clip_radii = border_geometry_corner_radii(border->drawing_bounds,
                                                border->clip_bounds,
                                                border->radius);
    }
    if (!border_add_rounded_rect(inner_clip_path,
                                 border->clip_bounds,
                                 clip_radii)) {
      goto draw_failed;
    }
  }
  if (!drawing_clip_between_rect_and_path(border->context,
                                          frame,
                                          inner_clip_path)) {
    goto draw_failed;
  }

  bool square = settings->border_style == BORDER_STYLE_SQUARE;
  float inset = -settings->border_width / 2.f;
  float corner_radius = settings->border_style == BORDER_STYLE_ROUND_UNIFORM
                        ? 9.0
                        : border->radius;

  if (square) {
    border_path = drawing_create_rect_path(path_rect, inset);
  } else {
    struct border_corner_radii path_radii = border_geometry_corner_radii(
        border->drawing_bounds,
        path_rect,
        corner_radius);
    CGMutablePathRef rounded_path = CGPathCreateMutable();
    if (!border_add_rounded_rect(rounded_path, path_rect, path_radii)) {
      if (rounded_path) CFRelease(rounded_path);
      goto draw_failed;
    }
    border_path = rounded_path;
  }
  if (!border_path) goto draw_failed;

  if (color_style.stype == COLOR_STYLE_SOLID) {
    if (!square
        && settings->border_style == BORDER_STYLE_ROUND_UNIFORM
        && !drawing_paint_path(border->context,
                               border_path,
                               path_rect,
                               colors,
                               color_style.glow,
                               true)) {
      goto draw_failed;
    }
    if (!drawing_paint_path(border->context,
                            border_path,
                            path_rect,
                            colors,
                            color_style.glow,
                            square)) {
      goto draw_failed;
    }
  } else if (color_style.stype == COLOR_STYLE_GRADIENT) {
    if (color_style.glow
        && !border_draw_gradient_glow(border->context,
                                      &color_style.gradient,
                                      border_path,
                                      10.0f,
                                      square)) {
      goto draw_failed;
    }

    if (!square
        && settings->border_style == BORDER_STYLE_ROUND_UNIFORM) {
      CGContextSaveGState(border->context);
      bool filled_gradient = border_draw_gradient_path(border->context,
                                                       gradient,
                                                       gradient_dir,
                                                       border_path,
                                                       true);
      CGContextRestoreGState(border->context);
      if (!filled_gradient) goto draw_failed;
    }

    CGContextSaveGState(border->context);
    bool drew_gradient = border_draw_gradient_path(border->context,
                                                   gradient,
                                                   gradient_dir,
                                                   border_path,
                                                   square);
    CGContextRestoreGState(border->context);
    if (!drew_gradient) goto draw_failed;
  }

  if (settings->show_background
      && border->effective_order != BORDER_ORDER_ABOVE) {
    CGContextRestoreGState(border->context);
    CGContextSaveGState(border->context);
    color_style = settings->background;
    if (color_style.stype == COLOR_STYLE_SOLID) {
      drawing_draw_filled_path(border->context,
                               inner_clip_path,
                               color_style.colors[0]);
    }
  }
  CFRelease(inner_clip_path);
  CFRelease(border_path);
  if (gradient) CGGradientRelease(gradient);
  CGContextFlush(border->context);
  CGContextRestoreGState(border->context);
  SLSFlushWindowContentRegion(border->cid, border->wid, NULL);
  if (window_frozen) SLSWindowThaw(border->cid, border->wid);
  return true;

draw_failed:
  border->needs_redraw = true;
  if (inner_clip_path) CFRelease(inner_clip_path);
  if (border_path) CFRelease(border_path);
  if (gradient) CGGradientRelease(gradient);
  CGContextRestoreGState(border->context);
  if (window_frozen) SLSWindowThaw(border->cid, border->wid);
  return false;
}

// The shape of a border window: its frame without the inside of the target
// window, so the window is only a ring around the target. The screenshot
// window picker (Shift-Command-4, Space) takes the topmost window under the
// pointer by its shape; with a full rectangle it took the border window
// instead of the window inside it (upstream issue #213).
//
// The hole stays clear of everything the border draws over the window: at
// most one border width (position=inside) along the edges, and around the
// rounded corners also the corner radius, so the hole is a cross of two
// rectangles. Returns NULL when the window is too small for a hole.
static CFTypeRef border_create_ring_region(struct border* border,
                                           CGRect frame,
                                           CFTypeRef frame_region,
                                           struct settings* settings) {
  CGFloat margin = settings->border_width + BORDER_PADDING;
  CGFloat edge_inset = margin + settings->border_width + 1.0;
  // style=round_uniform draws with a radius of 9 regardless of the window.
  CGFloat corner_radius = border->radius > 9.0 ? border->radius : 9.0;
  CGFloat corner_inset = edge_inset + corner_radius;
  if (frame.size.width <= 2.0 * corner_inset
      || frame.size.height <= 2.0 * corner_inset) {
    return NULL;
  }

  CGRect hole_rects[2] = {
    CGRectInset(frame, edge_inset, corner_inset),
    CGRectInset(frame, corner_inset, edge_inset),
  };
  CFTypeRef hole_region = NULL;
  if (CGSNewRegionWithRectList(hole_rects, 2, &hole_region) != kCGErrorSuccess
      || !hole_region) {
    return NULL;
  }
  CFTypeRef ring_region = NULL;
  if (CGSDiffRegion(frame_region, hole_region, &ring_region)
      != kCGErrorSuccess) {
    ring_region = NULL;
  }
  CFRelease(hole_region);
  return ring_region;
}

void border_create_window(struct border* border, CGRect frame, bool unmanaged, bool hidpi) {
  pthread_mutex_lock(&border->mutex);
  int cid = border->cid;
  border->wid = window_create(cid, frame, hidpi, unmanaged);
  if (!border->wid) {
    pthread_mutex_unlock(&border->mutex);
    return;
  }

  border->frame = frame;
  border->needs_redraw = true;
  border->context = SLWindowContextCreate(cid, border->wid, NULL);
  if (!border->context) {
    SLSReleaseWindow(cid, border->wid);
    border->wid = 0;
    pthread_mutex_unlock(&border->mutex);
    return;
  }
  CGContextSetInterpolationQuality(border->context, kCGInterpolationNone);

  if (!border->sid) border->sid = window_space_id(cid, border->target_wid);
  window_send_to_space(cid, border->wid, border->sid);
  pthread_mutex_unlock(&border->mutex);
}

static bool border_refresh_space(struct border* border, bool retry_helpers) {
  if (border->is_proxy) return true;

  uint64_t sid = window_direct_space_id(border->cid, border->target_wid);
  if (!sid) return false;

  uint64_t previous_sid = border->sid;
  bool sid_changed = sid != previous_sid;
  border->sid = sid;
  if (border->wid
      && border_space_should_migrate(previous_sid,
                                     sid,
                                     window_direct_space_id(border->cid,
                                                            border->wid),
                                     retry_helpers)) {
    window_recover_to_space(border->cid, border->wid, sid);
  }
  if (border->proxy && border->proxy->wid) {
    uint64_t previous_proxy_sid = border->proxy->sid;
    border->proxy->sid = sid;
    if (border_space_should_migrate(
            previous_proxy_sid,
            sid,
            window_direct_space_id(border->proxy->cid, border->proxy->wid),
            retry_helpers)) {
      window_recover_to_space(border->proxy->cid, border->proxy->wid, sid);
    }
  }
  if (sid_changed) {
    debug("Window %u moved to Space %llu\n", border->target_wid, sid);
  }
  return true;
}

// Takes over the window's current corner radius. A change needs a redraw and
// a new ring shape, which border_create_ring_region cuts with the radius.
static void border_set_radius(struct border* border, CGFloat radius) {
  if (border->radius == radius) return;
  debug("Window %u: corner radius %.1f -> %.1f\n",
        border->target_wid,
        (double)border->radius,
        (double)radius);
  border->radius = radius;
  border->inner_radius = border_window_inner_radius(radius);
  border->needs_redraw = true;
  border->frame = CGRectNull;
}

bool border_update_internal(struct border* border, struct settings* settings) {
  bool target_space_known = border_refresh_space(border, false);
  if (border->external_proxy_wid) return true;
  if (border_settings_hidden(settings)
      || border->closing
      || border->dock_animation_id
      || border->zooming) {
    border_hide(border);
    return false;
  }

  int cid = border->cid;
  bool update_succeeded = false;
  // The corner radius is read on every update, not only when the window is
  // first seen: it is 0 while the window is in native fullscreen.
  uint64_t tags = 0;
  bool radius_reported = false;
  double reported_radius = 0.0;
  if (window_query_tags_and_radius(cid,
                                   border->target_wid,
                                   &tags,
                                   &radius_reported,
                                   &reported_radius)
      && !border->is_proxy) {
    border_set_radius(border, border_window_radius(radius_reported,
                                                   reported_radius));
  }

  CGRect frame;
  if (!border_calculate_bounds(border, &frame, settings)) return false;

  border->sticky = tags & WINDOW_TAG_STICKY;
  if (!border->sticky && !is_space_visible(cid, border->sid)) return false;


  bool shown = false;
  SLSWindowIsOrderedIn(cid, border->target_wid, &shown);
  if (!shown && !border->is_proxy) {
    border_hide(border);
    return false;
  } 

  int level = window_level(cid, border->target_wid);
  int sub_level = window_sub_level(cid, border->target_wid);
  int helper_sub_level = sub_level;
  if (border->focused
      && !border->is_proxy
      && border->effective_order == BORDER_ORDER_ABOVE
      && sub_level < INT_MAX) {
    // Relative ordering alone can be ignored when WindowServer reorders the
    // front window on another display. A one-step sublevel offset preserves
    // the focused above relationship; the next inactive update restores the
    // target sublevel so inactive borders retain their normal stacking.
    helper_sub_level++;
  }

  if (!border->wid) {
    border_create_window(border,
                         frame,
                         border->is_proxy,
                         settings->hidpi  );
    if (!border->wid || !border->context) return false;
    // A new window is a full rectangle; set its ring shape below.
    if (!border->is_proxy) border->frame = CGRectNull;
  }

  // Focus is not committed until its helper has actually reached the target
  // Space. Space moves are asynchronous on recent macOS versions, so merely
  // submitting the move is not evidence that the border can be seen yet. A
  // cached target SID is likewise insufficient during a display transition.
  //
  // While the helper is on its way, it stays ordered out. When the target
  // Space is known, the helper still gets its new frame first: WindowServer
  // does not move a window to the Space of another display while its frame
  // is still on the old display, so a window dragged onto another display
  // would otherwise never get its border back.
  bool awaiting_space = false;
  if (border->focused) {
    uint64_t helper_sid = border->is_proxy || border->sticky
                          ? 0
                          : window_direct_space_id(cid, border->wid);
    if (!border_space_ready_for_focus(border->is_proxy,
                                      border->sticky,
                                      target_space_known,
                                      border->sid,
                                      helper_sid)) {
      debug("Border %u waits for Space %llu (helper on %llu)\n",
            border->target_wid,
            (unsigned long long)border->sid,
            (unsigned long long)helper_sid);
      border_hide(border);
      if (!target_space_known || !border->sid) return false;
      awaiting_space = true;
    }
  }

  bool updates_disabled = false;
  bool window_frozen = false;
  if (!CGRectEqualToRect(frame, border->frame)) {
    if (SLSDisableUpdate(cid) != kCGErrorSuccess) return false;
    updates_disabled = true;

    CFTypeRef frame_region = NULL;
    if (CGSNewRegionWithRect(&frame, &frame_region) != kCGErrorSuccess
        || !frame_region) {
      goto update_cleanup;
    }

    if (SLSWindowFreezeWithOptions(border->cid,
                                   border->wid,
                                   NULL) != kCGErrorSuccess) {
      CFRelease(frame_region);
      goto update_cleanup;
    }
    window_frozen = true;
    CFTypeRef ring_region = border->is_proxy
                            ? NULL
                            : border_create_ring_region(border,
                                                        frame,
                                                        frame_region,
                                                        settings);
    CGError shape_error = SLSSetWindowShape(border->cid,
                                            border->wid,
                                            border->origin.x,
                                            border->origin.y,
                                            ring_region ? ring_region
                                                        : frame_region);
    if (ring_region) CFRelease(ring_region);
    CFRelease(frame_region);
    if (shape_error != kCGErrorSuccess) goto update_cleanup;

    border->needs_redraw = true;
    border->frame = frame;
  }

  if (border->needs_redraw) {
    bool draw_succeeded = border_draw(border, frame, settings,
                                      window_frozen);
    window_frozen = false;
    if (!draw_succeeded) goto update_cleanup;
  }

  CFTypeRef transaction = SLSTransactionCreate(cid);
  if (!transaction) goto update_cleanup;
  // The SkyLight transaction mutators and commit routine do not expose a
  // reliable status result on current macOS releases. In particular, macOS 26
  // leaves an arbitrary value in the return register even when the operation
  // was queued and committed successfully. Treating that value as CGError
  // aborts the transaction before a fullscreen helper can leave its initial
  // (-9999, -9999) position.
  SLSTransactionMoveWindowWithGroup(transaction,
                                    border->wid,
                                    border->origin);

  if (!border->is_proxy) {
    CGAffineTransform transform = CGAffineTransformIdentity;
    transform.tx = -border->origin.x;
    transform.ty = -border->origin.y;
    SLSTransactionSetWindowTransform(transaction,
                                     border->wid,
                                     0,
                                     0,
                                     transform);
  }
  SLSTransactionSetWindowLevel(transaction, border->wid, level);
  SLSTransactionSetWindowSubLevel(transaction,
                                  border->wid,
                                  helper_sub_level);
  SLSTransactionOrderWindow(transaction,
                            border->wid,
                            awaiting_space ? 0 : border->effective_order,
                            border->target_wid);
  SLSTransactionCommit(transaction, 0);
  CFRelease(transaction);

  if (awaiting_space) {
    // The helper now sits at the window's new frame, so the move to the
    // target Space can succeed. Report failure: the border is not shown
    // yet, and the next refresh orders it in once the helper has arrived.
    window_recover_to_space(cid, border->wid, border->sid);
    goto update_cleanup;
  }

  uint64_t set_tags = (1ULL << 1) | (1ULL << 9);
  uint64_t clear_tags = 0;

  if (border->sticky) {
    set_tags |= WINDOW_TAG_STICKY;
    clear_tags |= (1ULL << 45);
  }

  CGError set_tags_error = SLSSetWindowTags(cid,
                                            border->wid,
                                            &set_tags,
                                            0x40);
  CGError clear_tags_error = SLSClearWindowTags(cid,
                                                border->wid,
                                                &clear_tags,
                                                0x40);
  if (set_tags_error != kCGErrorSuccess
      || clear_tags_error != kCGErrorSuccess) {
    goto update_cleanup;
  }
  update_succeeded = true;

update_cleanup:
  if (window_frozen) SLSWindowThaw(cid, border->wid);
  if (updates_disabled) SLSReenableUpdate(cid);
  return update_succeeded;
}

bool border_init(struct border* border, int cid) {
  if (!border) return false;
  memset(border, 0, sizeof(struct border));
  pthread_mutexattr_t mattr;
  if (pthread_mutexattr_init(&mattr) != 0) return false;
  bool mutex_ready = pthread_mutexattr_settype(&mattr,
                                               PTHREAD_MUTEX_RECURSIVE) == 0
                     && pthread_mutex_init(&border->mutex, &mattr) == 0;
  pthread_mutexattr_destroy(&mattr);
  if (!mutex_ready) return false;

  if (!animation_init(&border->animation)) {
    pthread_mutex_destroy(&border->mutex);
    return false;
  }
  if (cid) border->cid = cid;
  else border->cid = SLSMainConnectionID();
  return true;
}

struct border* border_create() {
  struct border* border = malloc(sizeof(struct border));
  if (!border) return NULL;
  if (!border_init(border, SLSMainConnectionID())) {
    free(border);
    return NULL;
  }
  return border;
}

static bool border_destroy_now(struct border* border) {
  if (!border) return true;

  pthread_mutex_lock(&border->mutex);
  border_hide(border);
  struct border* proxy = border->proxy;
  border->proxy = NULL;
  if (proxy && !border_destroy_now(proxy)) {
    border->proxy = proxy;
    pthread_mutex_unlock(&border->mutex);
    return false;
  }

  // Stop and drain callbacks before releasing any helper window or connection
  // referenced by an animation payload.
  if (!animation_destroy(&border->animation)) {
    pthread_mutex_unlock(&border->mutex);
    return false;
  }
  border_destroy_window(border);
  if (!border->is_proxy && border->cid != SLSMainConnectionID()) {
    SLSReleaseConnection(border->cid);
  }
  pthread_mutex_unlock(&border->mutex);
  pthread_mutex_destroy(&border->mutex);
  free(border);
  return true;
}

static void border_destroy_retry(struct border* border) {
  if (border_destroy_now(border)) return;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 250 * NSEC_PER_MSEC),
                 dispatch_get_main_queue(),
                 ^{
    border_destroy_retry(border);
  });
}

void border_destroy(struct border* border) {
  if (!border) return;
  pthread_mutex_lock(&border->mutex);
  if (border->destroying) {
    pthread_mutex_unlock(&border->mutex);
    return;
  }
  border->destroying = true;
  pthread_mutex_unlock(&border->mutex);
  border_hide(border);
  dispatch_async(dispatch_get_main_queue(), ^{
    border_destroy_retry(border);
  });
}

void border_move(struct border* border) {
  border_update(border, true);
}

void border_retry_space_migration(struct border* border) {
  pthread_mutex_lock(&border->mutex);
  (void)border_refresh_space(border, true);
  pthread_mutex_unlock(&border->mutex);
}

bool border_update(struct border* border, bool try_async) {
  (void)try_async;
  pthread_mutex_lock(&border->mutex);
  struct settings* settings = border_get_settings(border);
  bool update_succeeded = border_update_internal(border, settings);
  pthread_mutex_unlock(&border->mutex);
  return update_succeeded;
}

void border_hide(struct border* border) {
  pthread_mutex_lock(&border->mutex);
  if (border->wid) {
    CFTypeRef transaction = SLSTransactionCreate(border->cid);
    if (transaction) {
      SLSTransactionOrderWindow(transaction,
                                border->wid,
                                0,
                                border->target_wid);
      SLSTransactionCommit(transaction, 0);
      CFRelease(transaction);
    }
  }
  pthread_mutex_unlock(&border->mutex);
}

void border_unhide(struct border* border) {
  pthread_mutex_lock(&border->mutex);
  (void)border_refresh_space(border, false);
  struct settings* settings = border_get_settings(border);
  if (border_settings_hidden(settings)
      || border->closing
      || border->dock_animation_id
      || border->zooming
      || border->too_small
      || border->fullscreen
      || border->external_proxy_wid
      || (!border->sticky && !is_space_visible(border->cid, border->sid))) {
    pthread_mutex_unlock(&border->mutex);
    return;
  }

  if (border->wid) {
    CFTypeRef transaction = SLSTransactionCreate(border->cid);
    if (transaction) {
      SLSTransactionOrderWindow(transaction,
                                border->wid,
                                border->effective_order,
                                border->target_wid      );
      SLSTransactionCommit(transaction, 0);
      CFRelease(transaction);
    }
  }
  pthread_mutex_unlock(&border->mutex);
}
