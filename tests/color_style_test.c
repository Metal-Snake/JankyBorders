#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/parse.c"

bool g_blacklist_enabled = false;
struct table g_blacklist;
bool g_whitelist_enabled = false;
struct table g_whitelist;

static void assert_close(float actual, float expected) {
  assert(fabsf(actual - expected) < 0.0001f);
}

static void test_rounded_gradient_fill_uses_gradient(void) {
  enum { WIDTH = 32, HEIGHT = 32, BYTES_PER_PIXEL = 4 };
  uint8_t pixels[WIDTH * HEIGHT * BYTES_PER_PIXEL] = { 0 };
  CGColorSpaceRef color_space = CGColorSpaceCreateDeviceRGB();
  assert(color_space);
  CGContextRef context = CGBitmapContextCreate(
      pixels,
      WIDTH,
      HEIGHT,
      8,
      WIDTH * BYTES_PER_PIXEL,
      color_space,
      kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast);
  CGColorSpaceRelease(color_space);
  assert(context);

  drawing_set_fill(context, 0xff00ff00);
  struct gradient gradient_style = {
    .direction = TL_TO_BR,
    .color1 = 0xffff0000,
    .color2 = 0xff0000ff,
  };
  CGPoint direction[2];
  CGGradientRef gradient = drawing_create_gradient(
      &gradient_style,
      CGAffineTransformMakeScale(WIDTH, HEIGHT),
      direction);
  assert(gradient);
  assert(drawing_fill_rounded_gradient(context,
                                       gradient,
                                       direction,
                                       CGRectMake(2, 2, 28, 28),
                                       5.0f));
  CGContextFlush(context);

  size_t center = ((HEIGHT / 2) * WIDTH + (WIDTH / 2)) * BYTES_PER_PIXEL;
  assert(pixels[center + 3] > 240);
  assert(pixels[center] > 40);
  assert(pixels[center + 1] < 80);
  assert(pixels[center + 2] > 40);

  CGGradientRelease(gradient);

  // Angles as in CSS, in pixels: 90 runs left to right, 180 top to bottom
  // (y points up), 45 from the bottom left towards the top right.
  struct gradient angled = {
    .direction = ANGLE,
    .color1 = 0xffff0000,
    .color2 = 0xff0000ff,
    .middle = { 0xff00ff00 },
    .middle_count = 1,
    .angle = 90.0f,
  };
  CGAffineTransform size = CGAffineTransformMakeScale(200, 100);
  CGGradientRef angled_gradient = drawing_create_gradient(&angled, size,
                                                          direction);
  assert(angled_gradient);
  CGGradientRelease(angled_gradient);
  assert(fabs(direction[0].x - 0) < 0.01 && fabs(direction[0].y - 50) < 0.01);
  assert(fabs(direction[1].x - 200) < 0.01 && fabs(direction[1].y - 50) < 0.01);
  angled.angle = 180.0f;
  angled_gradient = drawing_create_gradient(&angled, size, direction);
  CGGradientRelease(angled_gradient);
  assert(fabs(direction[0].x - 100) < 0.01 && fabs(direction[0].y - 100) < 0.01);
  assert(fabs(direction[1].x - 100) < 0.01 && fabs(direction[1].y - 0) < 0.01);
  angled.angle = 45.0f;
  angled_gradient = drawing_create_gradient(&angled, size, direction);
  CGGradientRelease(angled_gradient);
  assert(direction[0].x < 100 && direction[0].y < 50);
  assert(direction[1].x > 100 && direction[1].y > 50);

  // The glow colour of a gradient is the mean of all its colours.
  float a, r, g, b;
  struct gradient three = { .color1 = 0xffff0000, .color2 = 0xff0000ff,
                            .middle = { 0xff00ff00 }, .middle_count = 1 };
  gradient_mix(&three, &a, &r, &g, &b);
  assert(fabsf(a - 1.0f) < 0.01f);
  assert(fabsf(r - 1.0f / 3.0f) < 0.01f && fabsf(g - 1.0f / 3.0f) < 0.01f);
  assert(fabsf(b - 1.0f / 3.0f) < 0.01f);

  CGContextRelease(context);
}

int main(void) {
  test_rounded_gradient_fill_uses_gradient();
  struct settings settings = {};
  char glow_gradient[] =
      "active_color=glow(gradient(top_left=0xffff0000,bottom_right=0xff0000ff))";
  char* glow_gradient_arguments[] = { glow_gradient };

  uint32_t mask = parse_settings(&settings, 1, glow_gradient_arguments);
  assert(mask == BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.stype == COLOR_STYLE_GRADIENT);
  assert(settings.active_window.glow);
  assert(settings.active_window.gradient.direction == TL_TO_BR);
  assert(settings.active_window.gradient.color1 == 0xffff0000);
  assert(settings.active_window.gradient.color2 == 0xff0000ff);

  char reverse_glow_gradient[] =
      "active_color=glow(gradient(top_right=0xff00ff00,bottom_left=0xffffffff))";
  char* reverse_glow_gradient_arguments[] = { reverse_glow_gradient };
  mask = parse_settings(&settings, 1, reverse_glow_gradient_arguments);
  assert(mask == BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.glow);
  assert(settings.active_window.gradient.direction == TR_TO_BL);

  // Vertical and horizontal gradients, also with glow
  char vertical[] = "active_color=gradient(top=0xffccffcc,bottom=0xff003b00)";
  char* vertical_arguments[] = { vertical };
  assert(parse_settings(&settings, 1, vertical_arguments)
         & BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.stype == COLOR_STYLE_GRADIENT);
  assert(settings.active_window.gradient.direction == T_TO_B);
  assert(settings.active_window.gradient.color1 == 0xffccffcc);
  assert(settings.active_window.gradient.color2 == 0xff003b00);
  char horizontal[] =
      "inactive_color=glow(gradient(left=0xff00ffff,right=0xffff00ff))";
  char* horizontal_arguments[] = { horizontal };
  assert(parse_settings(&settings, 1, horizontal_arguments)
         & BORDER_UPDATE_MASK_INACTIVE);
  assert(settings.inactive_window.gradient.direction == L_TO_R);
  assert(settings.inactive_window.glow);
  // More than two colours: the ones between the keys are the middle
  char rainbow[] = "active_color=gradient(top=0xffff0000,0xffffff00,"
                   "0xff00ff00,bottom=0xff0000ff)";
  char* rainbow_arguments[] = { rainbow };
  assert(parse_settings(&settings, 1, rainbow_arguments)
         & BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.gradient.direction == T_TO_B);
  assert(settings.active_window.gradient.color1 == 0xffff0000);
  assert(settings.active_window.gradient.middle_count == 2);
  assert(settings.active_window.gradient.middle[0] == 0xffffff00);
  assert(settings.active_window.gradient.middle[1] == 0xff00ff00);
  assert(settings.active_window.gradient.color2 == 0xff0000ff);

  char angled[] = "active_color=glow(gradient(angle=135,0xffff0080,"
                  "0xffff8c00,0xffffe600))";
  char* angled_arguments[] = { angled };
  assert(parse_settings(&settings, 1, angled_arguments)
         & BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.glow);
  assert(settings.active_window.gradient.direction == ANGLE);
  assert(settings.active_window.gradient.angle == 135.0f);
  assert(settings.active_window.gradient.middle_count == 1);
  assert(settings.active_window.gradient.color2 == 0xffffe600);

  const char* invalid_gradients[] = {
    // nine colours (eight at most)
    "active_color=gradient(angle=0,0xff000001,0xff000002,0xff000003,"
    "0xff000004,0xff000005,0xff000006,0xff000007,0xff000008,0xff000009)",
    "active_color=gradient(top=0xff000001,0xff000002,0xff000003,0xff000004,"
    "0xff000005,0xff000006,0xff000007,0xff000008,bottom=0xff000009)",
    "active_color=gradient(angle=90,0xffff0000)",      // one colour
    "active_color=gradient(angle=abc,0xff000000,0xffffffff)",
    "active_color=gradient(angle=,0xff000000,0xffffffff)",
    "active_color=gradient(top=0xff000000,,bottom=0xffffffff)",
  };
  for (size_t i = 0;
       i < sizeof(invalid_gradients) / sizeof(invalid_gradients[0]); ++i) {
    char* argument[] = { (char*)invalid_gradients[i] };
    assert(!(parse_settings(&settings, 1, argument)
             & BORDER_UPDATE_MASK_ACTIVE));
  }
  // Eight colours are fine.
  char eight[] = "active_color=gradient(left=0xff000001,0xff000002,"
                 "0xff000003,0xff000004,0xff000005,0xff000006,0xff000007,"
                 "right=0xff000008)";
  char* eight_arguments[] = { eight };
  assert(parse_settings(&settings, 1, eight_arguments)
         & BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.gradient.middle_count == 6);

  // The ends must match the direction
  char mixed[] = "active_color=gradient(top=0xff000000,right=0xffffffff)";
  char* mixed_arguments[] = { mixed };
  assert(!(parse_settings(&settings, 1, mixed_arguments)
           & BORDER_UPDATE_MASK_ACTIVE));

  char plain_gradient[] =
      "active_color=gradient(top_left=0xff010203,bottom_right=0xff040506)";
  char* plain_gradient_arguments[] = { plain_gradient };
  mask = parse_settings(&settings, 1, plain_gradient_arguments);
  assert(mask == BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.stype == COLOR_STYLE_GRADIENT);
  assert(!settings.active_window.glow);
  assert(settings.active_window.gradient.direction == TL_TO_BR);

  char solid_glow[] = "active_color=glow(0xff123456)";
  char* solid_glow_arguments[] = { solid_glow };
  mask = parse_settings(&settings, 1, solid_glow_arguments);
  assert(mask == BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.stype == COLOR_STYLE_SOLID);
  assert(settings.active_window.glow);
  for (int side = 0; side < BORDER_SIDE_COUNT; side++) {
    assert(settings.active_window.colors[side] == 0xff123456);
  }

  char plain_solid[] = "active_color=0xffabcdef";
  char* plain_solid_arguments[] = { plain_solid };
  mask = parse_settings(&settings, 1, plain_solid_arguments);
  assert(mask == BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.stype == COLOR_STYLE_SOLID);
  assert(!settings.active_window.glow);
  for (int side = 0; side < BORDER_SIDE_COUNT; side++) {
    assert(settings.active_window.colors[side] == 0xffabcdef);
  }

  char two_sides[] = "active_color=0xffff0000, 0xff0000ff";
  char* two_sides_arguments[] = { two_sides };
  mask = parse_settings(&settings, 1, two_sides_arguments);
  assert(mask == BORDER_UPDATE_MASK_ACTIVE);
  assert(settings.active_window.colors[BORDER_SIDE_TOP] == 0xffff0000);
  assert(settings.active_window.colors[BORDER_SIDE_RIGHT] == 0);
  assert(settings.active_window.colors[BORDER_SIDE_BOTTOM] == 0xff0000ff);
  assert(settings.active_window.colors[BORDER_SIDE_LEFT] == 0);

  char four_sides[] =
      "inactive_color=glow(0xff000001,0xff000002,0xff000003,0xff000004)";
  char* four_sides_arguments[] = { four_sides };
  mask = parse_settings(&settings, 1, four_sides_arguments);
  assert(mask == BORDER_UPDATE_MASK_INACTIVE);
  assert(settings.inactive_window.glow);
  for (int side = 0; side < BORDER_SIDE_COUNT; side++) {
    assert(settings.inactive_window.colors[side] == 0xff000001u + side);
  }

  struct color_style previous_background = settings.background;
  char invalid_background[] =
      "background_color=0xff000001,0xff000002";
  char* invalid_background_arguments[] = { invalid_background };
  mask = parse_settings(&settings, 1, invalid_background_arguments);
  assert(mask == 0);
  assert(memcmp(&settings.background,
                &previous_background,
                sizeof(struct color_style)) == 0);

  struct color_style previous_inactive = settings.inactive_window;
  char invalid_three_sides[] =
      "inactive_color=0xff000001,0xff000002,0xff000003";
  char* invalid_three_sides_arguments[] = { invalid_three_sides };
  mask = parse_settings(&settings, 1, invalid_three_sides_arguments);
  assert(mask == 0);
  assert(memcmp(&settings.inactive_window,
                &previous_inactive,
                sizeof(struct color_style)) == 0);

  char invalid_long_hex[] = "inactive_color=0x100000000";
  char* invalid_long_hex_arguments[] = { invalid_long_hex };
  mask = parse_settings(&settings, 1, invalid_long_hex_arguments);
  assert(mask == 0);
  assert(memcmp(&settings.inactive_window,
                &previous_inactive,
                sizeof(struct color_style)) == 0);

  struct color_style previous_gradient = settings.active_window;
  char invalid_long_gradient[] =
      "active_color=gradient(top_left=0x100000000,bottom_right=0xff000000)";
  char* invalid_long_gradient_arguments[] = { invalid_long_gradient };
  mask = parse_settings(&settings, 1, invalid_long_gradient_arguments);
  assert(mask == 0);
  assert(memcmp(&settings.active_window,
                &previous_gradient,
                sizeof(struct color_style)) == 0);

  char invalid_duplicate_prefix[] =
      "active_color=gradient(top_left=0x0xff,bottom_right=0xff000000)";
  char* invalid_duplicate_prefix_arguments[] = { invalid_duplicate_prefix };
  mask = parse_settings(&settings, 1, invalid_duplicate_prefix_arguments);
  assert(mask == 0);
  assert(memcmp(&settings.active_window,
                &previous_gradient,
                sizeof(struct color_style)) == 0);

  struct color_style previous_style = settings.active_window;
  char invalid[] = "active_color=glow(0xff123456)trailing";
  char* invalid_arguments[] = { invalid };
  mask = parse_settings(&settings, 1, invalid_arguments);
  assert(mask == 0);
  assert(memcmp(&settings.active_window,
                &previous_style,
                sizeof(struct color_style)) == 0);

  settings.border_style = BORDER_STYLE_ROUND;
  char style_none[] = "style=none";
  char* style_none_arguments[] = { style_none };
  mask = parse_settings(&settings, 1, style_none_arguments);
  assert(mask == BORDER_UPDATE_MASK_RECREATE_ALL);
  assert(settings.border_style == BORDER_STYLE_NONE);

  char style_round[] = "style=round";
  char* style_round_arguments[] = { style_round };
  mask = parse_settings(&settings, 1, style_round_arguments);
  assert(mask == BORDER_UPDATE_MASK_RECREATE_ALL);
  assert(settings.border_style == BORDER_STYLE_ROUND);

  char style_uniform[] = "style=u";
  char* style_uniform_arguments[] = { style_uniform };
  mask = parse_settings(&settings, 1, style_uniform_arguments);
  assert(mask == BORDER_UPDATE_MASK_ALL);
  assert(settings.border_style == BORDER_STYLE_ROUND_UNIFORM);

  char invalid_style[] = "style=banana";
  char* invalid_style_arguments[] = { invalid_style };
  mask = parse_settings(&settings, 1, invalid_style_arguments);
  assert(mask == 0);
  assert(settings.border_style == BORDER_STYLE_ROUND_UNIFORM);

  settings.border_width = 4.0f;
  char valid_width[] = "width=6.5";
  char* valid_width_arguments[] = { valid_width };
  mask = parse_settings(&settings, 1, valid_width_arguments);
  assert(mask == BORDER_UPDATE_MASK_ALL);
  assert_close(settings.border_width, 6.5f);

  const char* invalid_width_values[] = {
    "width=", "width=0", "width=-1", "width=nan", "width=inf",
    "width=4px", "width=1e9999"
  };
  for (size_t i = 0;
       i < sizeof(invalid_width_values) / sizeof(invalid_width_values[0]);
       ++i) {
    char* argument[] = { (char*)invalid_width_values[i] };
    mask = parse_settings(&settings, 1, argument);
    assert(mask == 0);
    assert_close(settings.border_width, 6.5f);
  }

  settings.border_order = BORDER_ORDER_BELOW;
  char order_above[] = "order=above";
  char* order_above_arguments[] = { order_above };
  mask = parse_settings(&settings, 1, order_above_arguments);
  assert(mask == BORDER_UPDATE_MASK_ALL);
  assert(settings.border_order == BORDER_ORDER_ABOVE);

  char order_below[] = "order=below";
  char* order_below_arguments[] = { order_below };
  mask = parse_settings(&settings, 1, order_below_arguments);
  assert(mask == BORDER_UPDATE_MASK_ALL);
  assert(settings.border_order == BORDER_ORDER_BELOW);

  // The upstream short forms are accepted again.
  char order_short_above[] = "order=a";
  char* order_short_above_arguments[] = { order_short_above };
  assert(parse_settings(&settings, 1, order_short_above_arguments)
         == BORDER_UPDATE_MASK_ALL);
  assert(settings.border_order == BORDER_ORDER_ABOVE);
  char order_short_below[] = "order=b";
  char* order_short_below_arguments[] = { order_short_below };
  assert(parse_settings(&settings, 1, order_short_below_arguments)
         == BORDER_UPDATE_MASK_ALL);
  assert(settings.border_order == BORDER_ORDER_BELOW);

  const char* invalid_order_values[] = {
    "order=ab", "order=anything", "order=below-trailing", "order="
  };
  for (size_t i = 0;
       i < sizeof(invalid_order_values) / sizeof(invalid_order_values[0]);
       ++i) {
    char* argument[] = { (char*)invalid_order_values[i] };
    mask = parse_settings(&settings, 1, argument);
    assert(mask == 0);
    assert(settings.border_order == BORDER_ORDER_BELOW);
  }

  float a, r, g, b;
  colors_mix(0xffff0000, 0xff0000ff, &a, &r, &g, &b);
  assert_close(a, 1.0f);
  assert_close(r, 0.5f);
  assert_close(g, 0.0f);
  assert_close(b, 0.5f);

  colors_mix(0x00ff0000, 0xff0000ff, &a, &r, &g, &b);
  assert_close(a, 0.5f);
  assert_close(r, 0.0f);
  assert_close(g, 0.0f);
  assert_close(b, 1.0f);

  puts("color style parsing and glow mixing: ok");
  return 0;
}
