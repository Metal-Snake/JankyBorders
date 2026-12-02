#pragma once
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdbool.h>

#define BORDER_SIDE_OVERLAP 0.25f
#define BORDER_SIDE_OUTSET 1000.0f

enum border_side {
  BORDER_SIDE_TOP,
  BORDER_SIDE_RIGHT,
  BORDER_SIDE_BOTTOM,
  BORDER_SIDE_LEFT,
  BORDER_SIDE_COUNT
};

// A gradient has up to GRADIENT_MAX_COLORS colours: color1 at the start,
// the middle colours in order, color2 at the end, evenly spaced.
#define GRADIENT_MAX_COLORS 8
#define GRADIENT_MAX_MIDDLE (GRADIENT_MAX_COLORS - 2)

struct gradient {
  // top left to bottom right, top right to bottom left, top to bottom,
  // left to right, or a free angle (as in CSS: 0 = bottom to top,
  // 90 = left to right, 180 = top to bottom)
  enum { TL_TO_BR, TR_TO_BL, T_TO_B, L_TO_R, ANGLE } direction;
  uint32_t color1;
  uint32_t color2;
  uint32_t middle[GRADIENT_MAX_MIDDLE];
  int middle_count;
  float angle;  // degrees, only for ANGLE
};

// Number of colours of a gradient and the colour at index (0 = start).
static inline int gradient_color_count(const struct gradient* gradient) {
  return 2 + gradient->middle_count;
}

static inline uint32_t gradient_color(const struct gradient* gradient,
                                      int index) {
  if (index == 0) return gradient->color1;
  if (index == gradient_color_count(gradient) - 1) return gradient->color2;
  return gradient->middle[index - 1];
}

static inline void colors_from_hex(uint32_t hex, float* a, float* r, float* g, float* b) {
  *a = ((hex >> 24) & 0xff) / 255.f;
  *r = ((hex >> 16) & 0xff) / 255.f;
  *g = ((hex >> 8) & 0xff) / 255.f;
  *b = ((hex >> 0) & 0xff) / 255.f;
}

static inline void colors_mix(uint32_t color1,
                              uint32_t color2,
                              float* a,
                              float* r,
                              float* g,
                              float* b) {
  float a1, r1, g1, b1;
  float a2, r2, g2, b2;
  colors_from_hex(color1, &a1, &r1, &g1, &b1);
  colors_from_hex(color2, &a2, &r2, &g2, &b2);

  float alpha_sum = a1 + a2;
  *a = alpha_sum / 2.0f;
  if (alpha_sum > 0.0f) {
    *r = (r1 * a1 + r2 * a2) / alpha_sum;
    *g = (g1 * a1 + g2 * a2) / alpha_sum;
    *b = (b1 * a1 + b2 * a2) / alpha_sum;
  } else {
    *r = 0.0f;
    *g = 0.0f;
    *b = 0.0f;
  }
}

// The alpha-weighted mean of all colours of a gradient (its glow colour);
// for two colours the same as colors_mix.
static inline void gradient_mix(const struct gradient* gradient,
                                float* a, float* r, float* g, float* b) {
  int count = gradient_color_count(gradient);
  float alpha_sum = 0.0f, red = 0.0f, green = 0.0f, blue = 0.0f;
  for (int i = 0; i < count; ++i) {
    float ca, cr, cg, cb;
    colors_from_hex(gradient_color(gradient, i), &ca, &cr, &cg, &cb);
    alpha_sum += ca;
    red += cr * ca;
    green += cg * ca;
    blue += cb * ca;
  }
  *a = alpha_sum / (float)count;
  *r = alpha_sum > 0.0f ? red / alpha_sum : 0.0f;
  *g = alpha_sum > 0.0f ? green / alpha_sum : 0.0f;
  *b = alpha_sum > 0.0f ? blue / alpha_sum : 0.0f;
}

static inline void drawing_set_fill(CGContextRef context, uint32_t color) {
  float a,r,g,b;
  colors_from_hex(color, &a, &r, &g, &b);
  CGContextSetRGBFillColor(context, r, g, b, a);
}

static inline void drawing_set_stroke(CGContextRef context, uint32_t color) {
  float a,r,g,b;
  colors_from_hex(color, &a, &r, &g, &b);
  CGContextSetRGBStrokeColor(context, r, g, b, a);
}

static inline void drawing_set_stroke_and_fill(CGContextRef context, uint32_t color, bool glow) {
  float a,r,g,b;
  colors_from_hex(color, &a, &r, &g, &b);
  CGContextSetRGBFillColor(context, r, g, b, a);
  CGContextSetRGBStrokeColor(context, r, g, b, a);

  if (glow) {
    CGColorRef color_ref = CGColorCreateGenericRGB(r, g, b, 1.0);
    if (color_ref) {
      CGContextSetShadowWithColor(context, CGSizeZero, 10.0, color_ref);
      CGColorRelease(color_ref);
    }
  }
}

static inline bool drawing_clip_between_rect_and_path(CGContextRef context,
                                                      CGRect frame,
                                                      CGPathRef path) {
  if (!context || !path) return false;
  CGMutablePathRef clip_path = CGPathCreateMutable();
  if (!clip_path) return false;
  CGPathAddRect(clip_path, NULL, frame);
  CGPathAddPath(clip_path, NULL, path);
  CGContextAddPath(context, clip_path);
  CGContextEOClip(context);
  CFRelease(clip_path);
  return true;
}

static inline bool drawing_add_rect_with_inset(CGContextRef context,
                                               CGRect rect,
                                               float inset) {
  if (!context) return false;
  CGRect square_rect = CGRectInset(rect, inset, inset);
  CGPathRef square_path = CGPathCreateWithRect(square_rect, NULL);
  if (!square_path) return false;
  CGContextAddPath(context, square_path);
  CFRelease(square_path);
  return true;
}

static inline bool drawing_add_rounded_rect(CGContextRef context,
                                            CGRect rect,
                                            float border_radius) {
  if (!context) return false;
  CGPathRef stroke_path = CGPathCreateWithRoundedRect(rect,
                                                      border_radius,
                                                      border_radius,
                                                      NULL          );
  if (!stroke_path) return false;

  CGContextAddPath(context, stroke_path);
  CFRelease(stroke_path);
  return true;
}

static inline CGPathRef drawing_create_rect_path(CGRect rect, float inset) {
  return CGPathCreateWithRect(CGRectInset(rect, inset, inset), NULL);
}

static inline CGPathRef drawing_create_rounded_rect_path(CGRect rect, float border_radius) {
  return CGPathCreateWithRoundedRect(rect,
                                     border_radius,
                                     border_radius,
                                     NULL          );
}

static inline bool drawing_clip_to_side(CGContextRef context,
                                        CGRect rect,
                                        enum border_side side) {
  if (!context) return false;
  bool horizontal = side == BORDER_SIDE_TOP || side == BORDER_SIDE_BOTTOM;
  float half_depth = 0.5f * (horizontal ? rect.size.height : rect.size.width);
  float half_length = 0.5f * (horizontal ? rect.size.width : rect.size.height)
                      + BORDER_SIDE_OVERLAP;
  float depth = fminf(half_depth, half_length);

  CGPoint region[] = {
    { -(half_length + BORDER_SIDE_OUTSET),
        half_depth + BORDER_SIDE_OUTSET },
    {  (half_length + BORDER_SIDE_OUTSET),
        half_depth + BORDER_SIDE_OUTSET },
    {  (half_length - depth), half_depth - depth },
    { -(half_length - depth), half_depth - depth }
  };
  CGAffineTransform transform =
      CGAffineTransformRotate(CGAffineTransformMakeTranslation(
                                  CGRectGetMidX(rect),
                                  CGRectGetMidY(rect)),
                              -M_PI_2 * side);
  CGMutablePathRef path = CGPathCreateMutable();
  if (!path) return false;
  CGPathAddLines(path, &transform, region, 4);
  CGPathCloseSubpath(path);
  CGContextAddPath(context, path);
  CGContextClip(context);
  CFRelease(path);
  return true;
}

static inline bool colors_are_uniform(const uint32_t colors[BORDER_SIDE_COUNT]) {
  return colors[0] == colors[1]
         && colors[0] == colors[2]
         && colors[0] == colors[3];
}

static inline bool drawing_paint_path(
    CGContextRef context,
    CGPathRef path,
    CGRect rect,
    const uint32_t colors[BORDER_SIDE_COUNT],
    bool glow,
    bool fill) {
  if (!context || !path) return false;
  bool per_side = colors && !colors_are_uniform(colors);
  int pass_count = per_side ? BORDER_SIDE_COUNT : 1;
  for (int side = 0; side < pass_count; side++) {
    if (colors && !(colors[side] & 0xff000000)) continue;

    CGContextSaveGState(context);
    if (per_side && !drawing_clip_to_side(context, rect, side)) {
      CGContextRestoreGState(context);
      return false;
    }
    if (colors) drawing_set_stroke_and_fill(context, colors[side], glow);
    CGContextAddPath(context, path);
    if (fill) CGContextFillPath(context);
    else CGContextStrokePath(context);
    CGContextRestoreGState(context);
  }
  return true;
}

static inline bool drawing_draw_square_with_inset(
    CGContextRef context,
    CGRect rect,
    float inset,
    const uint32_t colors[BORDER_SIDE_COUNT],
    bool glow) {
  CGPathRef path = drawing_create_rect_path(rect, inset);
  if (!path) return false;
  bool result = drawing_paint_path(context, path, rect, colors, glow, true);
  CFRelease(path);
  return result;
}

static inline bool drawing_draw_square_gradient_with_inset(
    CGContextRef context,
    CGGradientRef gradient,
    CGPoint dir[2],
    CGRect rect,
    float inset) {
  if (!gradient || !drawing_add_rect_with_inset(context, rect, inset)) {
    return false;
  }
  CGContextClip(context);
  CGContextDrawLinearGradient(context, gradient, dir[0], dir[1], 0);
  return true;
}

static inline bool drawing_draw_rounded_rect_with_inset(
    CGContextRef context,
    CGRect rect,
    float border_radius,
    bool fill,
    const uint32_t colors[BORDER_SIDE_COUNT],
    bool glow) {
  CGPathRef path = drawing_create_rounded_rect_path(rect, border_radius);
  if (!path) return false;
  bool result = drawing_paint_path(context, path, rect, colors, glow, fill);
  CFRelease(path);
  return result;
}

static inline bool drawing_draw_rounded_gradient_with_inset(
    CGContextRef context,
    CGGradientRef gradient,
    CGPoint dir[2],
    CGRect rect,
    float border_radius) {
  if (!gradient
      || !drawing_add_rounded_rect(context, rect, border_radius)) {
    return false;
  }
  CGContextReplacePathWithStrokedPath(context);
  CGContextClip(context);
  CGContextDrawLinearGradient(context, gradient, dir[0], dir[1], 0);
  return true;
}

static inline bool drawing_fill_rounded_gradient(
    CGContextRef context,
    CGGradientRef gradient,
    CGPoint dir[2],
    CGRect rect,
    float border_radius) {
  if (!gradient
      || !drawing_add_rounded_rect(context, rect, border_radius)) {
    return false;
  }
  CGContextClip(context);
  CGContextDrawLinearGradient(context, gradient, dir[0], dir[1], 0);
  return true;
}

static inline void drawing_draw_filled_path(CGContextRef context, CGPathRef path, uint32_t color) {
  drawing_set_fill(context, color);
  drawing_set_stroke(context, 0);
  CGContextAddPath(context, path);
  CGContextFillPath(context);
}

static inline CGGradientRef drawing_create_gradient(const struct gradient* gradient, CGAffineTransform trans, CGPoint direction[2]) {
  // All colours, evenly spaced (CoreGraphics does that without locations).
  int count = gradient_color_count(gradient);
  CGColorRef colors[GRADIENT_MAX_COLORS] = { NULL };
  bool created = true;
  for (int i = 0; i < count; ++i) {
    float a, r, g, b;
    colors_from_hex(gradient_color(gradient, i), &a, &r, &g, &b);
    colors[i] = CGColorCreateSRGB(r, g, b, a);
    if (!colors[i]) created = false;
  }
  CFArrayRef color_array = created
      ? CFArrayCreate(NULL, (const void**)colors, count, &kCFTypeArrayCallBacks)
      : NULL;
  for (int i = 0; i < count; ++i) {
    if (colors[i]) CGColorRelease(colors[i]);
  }
  if (!color_array) return NULL;
  CGGradientRef result = CGGradientCreateWithColors(NULL, color_array, NULL);
  CFRelease(color_array);

  if (gradient->direction == ANGLE) {
    // As in CSS: the line runs through the centre at the given angle
    // (clockwise from "towards the top") and is just long enough for the
    // corners to get the first and last colour. Computed in pixels, so the
    // angle is the same on wide and tall windows; y points up here.
    double width = trans.a;
    double height = trans.d;
    double radians = gradient->angle * M_PI / 180.0;
    double dx = sin(radians);
    double dy = cos(radians);
    double half_length = (fabs(width * dx) + fabs(height * dy)) / 2.0;
    direction[0] = CGPointMake(width / 2.0 - dx * half_length,
                               height / 2.0 - dy * half_length);
    direction[1] = CGPointMake(width / 2.0 + dx * half_length,
                               height / 2.0 + dy * half_length);
    return result;
  }

  if (gradient->direction == TR_TO_BL) {
    direction[0] = CGPointMake(1, 1);
    direction[1] = CGPointZero;
  } else if (gradient->direction == TL_TO_BR) {
    direction[0] = CGPointMake(0, 1);
    direction[1] = CGPointMake(1, 0);
  } else if (gradient->direction == T_TO_B) {
    // The context's y axis points up, so the top edge is y = 1.
    direction[0] = CGPointMake(0.5, 1);
    direction[1] = CGPointMake(0.5, 0);
  } else if (gradient->direction == L_TO_R) {
    direction[0] = CGPointMake(0, 0.5);
    direction[1] = CGPointMake(1, 0.5);
  }
  direction[0] = CGPointApplyAffineTransform(direction[0], trans);
  direction[1] = CGPointApplyAffineTransform(direction[1], trans);
  return result;
}
