#include "parse.h"
#include "active_only.h"
#include "border.h"
#include "hashtable.h"
#include "mode_options.h"
#include "app_rules.h"
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

const char* g_parse_warning_context = NULL;
bool g_parse_quiet = false;

// Prints "[?] Borders: <context>: <message>" ("[!]" for level '!'). The
// context names the origin of the option, e.g. "neon:3" for line 3 of a
// configuration file, and is left out when it is not set.
static void parse_warn(char level, const char* format, ...) {
  if (g_parse_quiet) return;
  printf("[%c] Borders: ", level);
  if (g_parse_warning_context) printf("%s: ", g_parse_warning_context);
  va_list arguments;
  va_start(arguments, format);
  vprintf(format, arguments);
  va_end(arguments);
  printf("\n");
}

static bool str_starts_with(char* string, char* prefix) {
  if (!string || !prefix) return false;
  if (strlen(string) < strlen(prefix)) return false;
  if (strncmp(prefix, string, strlen(prefix)) == 0) return true;
  return false;
}

static bool parse_u32_argument(const char* argument,
                               const char* prefix,
                               uint32_t* value) {
  if (!argument || !prefix || !value) return false;
  size_t prefix_length = strlen(prefix);
  if (strncmp(argument, prefix, prefix_length) != 0) return false;

  const char* number = argument + prefix_length;
  if (*number < '0' || *number > '9') return false;
  errno = 0;
  char* end = NULL;
  unsigned long parsed = strtoul(number, &end, 10);
  if (errno != 0 || !end || *end != '\0' || parsed > UINT32_MAX) return false;
  *value = (uint32_t)parsed;
  return true;
}

static bool parse_width_argument(const char* argument, float* width) {
  static const char prefix[] = "width=";
  if (!argument || !width
      || strncmp(argument, prefix, sizeof(prefix) - 1) != 0) {
    return false;
  }

  const char* number = argument + sizeof(prefix) - 1;
  if (*number == '\0') return false;

  errno = 0;
  char* end = NULL;
  float parsed = strtof(number, &end);
  if (errno == ERANGE
      || end == number
      || !end
      || *end != '\0'
      || !isfinite(parsed)
      || parsed <= 0.0f) {
    return false;
  }

  *width = parsed;
  return true;
}

static bool parse_order_argument(const char* argument, int* order) {
  if (!argument || !order) return false;
  // "a" and "b" are the short forms upstream accepted (it only read the
  // first letter); style= keeps its short forms too.
  if (strcmp(argument, "order=above") == 0
      || strcmp(argument, "order=a") == 0) {
    *order = BORDER_ORDER_ABOVE;
    return true;
  }
  if (strcmp(argument, "order=below") == 0
      || strcmp(argument, "order=b") == 0) {
    *order = BORDER_ORDER_BELOW;
    return true;
  }
  return false;
}

static bool parse_list(struct table* list, char* token, bool* enabled) {
  if (!list || !token || !enabled) return false;

  size_t token_len = strlen(token);
  if (token_len == SIZE_MAX) return false;

  char* copy = malloc(token_len + 1);
  if (!copy) return false;
  memcpy(copy, token, token_len + 1);

  struct table parsed = { 0 };
  int capacity = list->capacity > 0 ? list->capacity : 64;
  if (!table_init(&parsed, capacity, list->hash, list->cmp)) {
    free(copy);
    return false;
  }

  char* name;
  char* cursor = copy;
  bool entry_found = false;

  while((name = strsep(&cursor, ","))) {
    if (strlen(name) > 0) {
      if (!_table_add(&parsed, name, strlen(name) + 1, (void*)true)) {
        table_free(&parsed);
        free(copy);
        return false;
      }
      entry_found = true;
    }
  }

  struct table previous = *list;
  *list = parsed;
  table_free(&previous);
  free(copy);
  *enabled = entry_found;
  return true;
}

static int hex_digit_value(char digit) {
  if (digit >= '0' && digit <= '9') return digit - '0';
  if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
  if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
  return -1;
}

static void skip_inline_space(const char** cursor) {
  while (**cursor == ' ' || **cursor == '\t') (*cursor)++;
}

static bool parse_hex_color(const char** cursor, uint32_t* color) {
  if ((*cursor)[0] != '0' || (*cursor)[1] != 'x') return false;
  *cursor += 2;

  uint32_t value = 0;
  int digits = 0;
  int digit;
  while ((digit = hex_digit_value(**cursor)) >= 0) {
    if (digits == 8) return false;
    value = (value << 4) | (uint32_t)digit;
    digits++;
    (*cursor)++;
  }
  if (!digits) return false;

  *color = value;
  return true;
}

static bool consume_literal(const char** cursor, const char* literal) {
  size_t length = strlen(literal);
  if (strncmp(*cursor, literal, length) != 0) return false;
  *cursor += length;
  return true;
}

// The names of the two ends of each gradient direction, as written in
// gradient(<start>=0x...,<end>=0x...).
static const char* gradient_start_name(int direction) {
  switch (direction) {
    case TL_TO_BR: return "top_left";
    case TR_TO_BL: return "top_right";
    case T_TO_B:   return "top";
    default:       return "left";
  }
}

static const char* gradient_end_name(int direction) {
  switch (direction) {
    case TL_TO_BR: return "bottom_right";
    case TR_TO_BL: return "bottom_left";
    case T_TO_B:   return "bottom";
    default:       return "right";
  }
}

// Stores colors (start, middle ..., end) in gradient.
static void gradient_set_colors(struct gradient* gradient,
                                const uint32_t* colors, int count) {
  gradient->color1 = colors[0];
  gradient->color2 = colors[count - 1];
  gradient->middle_count = count - 2;
  for (int i = 0; i < count - 2; ++i) gradient->middle[i] = colors[i + 1];
}

// Parses what is inside gradient(...):
//   <start>=C,[C,...]<end>=C   e.g. top=0xff..,0xff..,bottom=0xff..
//   angle=<degrees>,C,C[,C...]
// with 2 to GRADIENT_MAX_COLORS colours.
static bool parse_gradient_body(const char** cursor,
                                struct gradient* gradient) {
  uint32_t colors[GRADIENT_MAX_COLORS];
  int count = 0;

  if (consume_literal(cursor, "angle=")) {
    char* end = NULL;
    errno = 0;
    float angle = strtof(*cursor, &end);
    if (end == *cursor || errno == ERANGE || !isfinite(angle)) return false;
    *cursor = end;
    while (consume_literal(cursor, ",")) {
      if (count == GRADIENT_MAX_COLORS
          || !parse_hex_color(cursor, &colors[count])) {
        return false;
      }
      count++;
    }
    if (count < 2) return false;
    gradient->direction = ANGLE;
    gradient->angle = fmodf(angle, 360.0f);
    gradient_set_colors(gradient, colors, count);
    return true;
  }

  const int directions[] = { TL_TO_BR, TR_TO_BL, T_TO_B, L_TO_R };
  for (size_t i = 0; i < sizeof(directions) / sizeof(directions[0]); ++i) {
    char start[24];
    char end[24];
    snprintf(start, sizeof(start), "%s=", gradient_start_name(directions[i]));
    snprintf(end, sizeof(end), ",%s=", gradient_end_name(directions[i]));
    if (!consume_literal(cursor, start)) continue;

    // The first colour, then middle colours until the end key.
    if (!parse_hex_color(cursor, &colors[count++])) return false;
    while (!consume_literal(cursor, end)) {
      if (count == GRADIENT_MAX_COLORS - 1
          || !consume_literal(cursor, ",")
          || !parse_hex_color(cursor, &colors[count])) {
        return false;
      }
      count++;
    }
    if (!parse_hex_color(cursor, &colors[count++])) return false;
    gradient->direction = directions[i];
    gradient_set_colors(gradient, colors, count);
    return true;
  }
  return false;
}

static bool parse_gradient(struct color_style* style,
                           const char* token,
                           bool glow) {
  const char* cursor = token;
  struct gradient gradient = { 0 };
  if (!consume_literal(&cursor, glow ? "=glow(gradient(" : "=gradient(")
      || !parse_gradient_body(&cursor, &gradient)
      || strcmp(cursor, glow ? "))" : ")") != 0) {
    return false;
  }
  style->stype = COLOR_STYLE_GRADIENT;
  style->glow = glow;
  style->gradient = gradient;
  return true;
}

static bool parse_color_list(uint32_t colors[BORDER_SIDE_COUNT],
                             const char* token,
                             char terminator,
                             bool allow_per_edge) {
  uint32_t parsed[BORDER_SIDE_COUNT] = {0};
  int count = 0;
  const char* cursor = token;

  while (count < BORDER_SIDE_COUNT) {
    skip_inline_space(&cursor);
    if (!parse_hex_color(&cursor, &parsed[count])) return false;
    count++;
    skip_inline_space(&cursor);
    if (*cursor != ',') break;
    cursor++;
  }

  skip_inline_space(&cursor);
  if (terminator) {
    if (*cursor != terminator || cursor[1] != '\0') return false;
  } else if (*cursor != '\0') {
    return false;
  }

  if (!allow_per_edge && count != 1) return false;
  if (count == 1) {
    for (int side = 0; side < BORDER_SIDE_COUNT; side++) {
      colors[side] = parsed[0];
    }
  } else if (count == 2) {
    colors[BORDER_SIDE_TOP] = parsed[0];
    colors[BORDER_SIDE_RIGHT] = 0;
    colors[BORDER_SIDE_BOTTOM] = parsed[1];
    colors[BORDER_SIDE_LEFT] = 0;
  } else if (count == BORDER_SIDE_COUNT) {
    memcpy(colors, parsed, sizeof(parsed));
  } else {
    return false;
  }
  return true;
}

static bool parse_solid(struct color_style* style,
                        const char* token,
                        bool glow,
                        bool allow_per_edge) {
  const char* prefix = glow ? "=glow(" : "=";
  size_t prefix_length = strlen(prefix);
  if (strncmp(token, prefix, prefix_length) != 0) return false;

  uint32_t colors[BORDER_SIDE_COUNT];
  if (!parse_color_list(colors,
                        token + prefix_length,
                        glow ? ')' : '\0',
                        allow_per_edge)) {
    return false;
  }

  style->stype = COLOR_STYLE_SOLID;
  style->glow = glow;
  memcpy(style->colors, colors, sizeof(colors));
  return true;
}

static bool parse_color(struct color_style* style,
                        const char* token,
                        bool allow_per_edge) {
  if (parse_gradient(style, token, true)
      || parse_gradient(style, token, false)) {
    return true;
  }
  if (parse_solid(style, token, true, allow_per_edge)
      || parse_solid(style, token, false, allow_per_edge)) {
    return true;
  }

  parse_warn('?', "Invalid color argument color%s", token);

  return false;
}

static bool parse_border_style(const char* argument, char* style) {
  static const struct {
    const char* name;
    char value;
  } styles[] = {
    { "round", BORDER_STYLE_ROUND },
    { "r", BORDER_STYLE_ROUND },
    { "uniform", BORDER_STYLE_ROUND_UNIFORM },
    { "u", BORDER_STYLE_ROUND_UNIFORM },
    { "square", BORDER_STYLE_SQUARE },
    { "s", BORDER_STYLE_SQUARE },
    { "none", BORDER_STYLE_NONE },
    { "n", BORDER_STYLE_NONE }
  };

  if (strncmp(argument, "style=", 6) != 0) return false;
  const char* value = argument + 6;
  for (size_t i = 0; i < sizeof(styles) / sizeof(styles[0]); i++) {
    if (strcmp(value, styles[i].name) == 0) {
      *style = styles[i].value;
      return true;
    }
  }
  return false;
}

static uint32_t parse_settings_internal(struct settings* settings,
                                        int count,
                                        char** arguments,
                                        bool global_controls) {
  if (!settings || count <= 0 || !arguments) return 0;
  static char active_color[] = "active_color";
  static char inactive_color[] = "inactive_color";
  static char background_color[] = "background_color";
  static char blacklist[] = "blacklist=";
  static char whitelist[] = "whitelist=";

  uint32_t update_mask = 0;
  for (int i = 0; i < count; i++) {
    if (!arguments[i]) continue;
    bool active_only = settings->active_only;
    if (str_starts_with(arguments[i], active_color)) {
      if (parse_color(&settings->active_window,
                      arguments[i] + strlen(active_color),
                      true                                )) {
        update_mask |= BORDER_UPDATE_MASK_ACTIVE;
      }
    }
    else  if (str_starts_with(arguments[i], inactive_color)) {
      if (parse_color(&settings->inactive_window,
                      arguments[i] + strlen(inactive_color),
                      true                                  )) {
        update_mask |= BORDER_UPDATE_MASK_INACTIVE;
      }
    }
    else if (strcmp(arguments[i], "flash") == 0
             || str_starts_with(arguments[i], "flash=")) {
      // A command, carried out by the message handler: let the focused
      // border blink, optionally in the colour given here.
      struct color_style flash;
      if (global_controls
          && (arguments[i][strlen("flash")] == '\0'
              || parse_color(&flash, arguments[i] + strlen("flash"), false))) {
        update_mask |= BORDER_UPDATE_MASK_SETTING;
      }
    }
    else if (str_starts_with(arguments[i], background_color)) {
      struct color_style bg;
      if (parse_color(&bg,
                      arguments[i] + strlen(background_color),
                      false                                  )) {
        if (bg.stype == COLOR_STYLE_GRADIENT) {
          parse_warn('?', "background_color does not support gradients");
        } else {
          settings->background = bg;
          update_mask |= BORDER_UPDATE_MASK_ALL;
          settings->show_background =
              settings->background.colors[0] & 0xff000000;
        }
      }
    }
    else if (str_starts_with(arguments[i], blacklist)) {
      if (global_controls) {
        bool enabled = false;
        if (parse_list(&g_blacklist,
                       arguments[i] + strlen(blacklist),
                       &enabled)) {
          g_blacklist_enabled = enabled;
          update_mask |= BORDER_UPDATE_MASK_RECREATE_ALL;
        } else {
          printf("[!] Borders: Failed to update blacklist\n");
        }
      }
    }
    else if (str_starts_with(arguments[i], whitelist)) {
      if (global_controls) {
        bool enabled = false;
        if (parse_list(&g_whitelist,
                       arguments[i] + strlen(whitelist),
                       &enabled)) {
          g_whitelist_enabled = enabled;
          update_mask |= BORDER_UPDATE_MASK_RECREATE_ALL;
        } else {
          printf("[!] Borders: Failed to update whitelist\n");
        }
      }
    }
    else if (parse_width_argument(arguments[i], &settings->border_width)) {
      update_mask |= BORDER_UPDATE_MASK_ALL;
    }
    else if (parse_order_argument(arguments[i], &settings->border_order)) {
      update_mask |= BORDER_UPDATE_MASK_ALL;
    }
    else if (str_starts_with(arguments[i], "style=")) {
      char style;
      if (parse_border_style(arguments[i], &style)) {
        bool recreate = settings->border_style == BORDER_STYLE_NONE
                        || style == BORDER_STYLE_NONE;
        settings->border_style = style;
        update_mask |= recreate
                       ? BORDER_UPDATE_MASK_RECREATE_ALL
                       : BORDER_UPDATE_MASK_ALL;
      } else {
        parse_warn('?', "Invalid argument '%s'", arguments[i]);
      }
    }
    else if (str_starts_with(arguments[i], "position=")
             && border_position_parse(arguments[i] + strlen("position="),
                                      &settings->border_position)) {
      update_mask |= BORDER_UPDATE_MASK_ALL;
    }
    else if (strcmp(arguments[i], "corner_fill=on") == 0) {
      settings->corner_fill = true;
      update_mask |= BORDER_UPDATE_MASK_ALL;
    }
    else if (strcmp(arguments[i], "corner_fill=off") == 0) {
      settings->corner_fill = false;
      update_mask |= BORDER_UPDATE_MASK_ALL;
    }
    else if (strcmp(arguments[i], "hidpi=on") == 0) {
      update_mask |= BORDER_UPDATE_MASK_RECREATE_ALL;
      settings->hidpi = true;
    }
    else if (strcmp(arguments[i], "hidpi=off") == 0) {
      update_mask |= BORDER_UPDATE_MASK_RECREATE_ALL;
      settings->hidpi = false;
    }
    else if (str_starts_with(arguments[i], "ax_focus=")) {
      // Moved to the config file as a11y=on|off (it is not part of the
      // appearance, and a theme switch reset it).
      parse_warn('?', "'%s' is ignored: the accessibility API is switched "
                 "with a11y=on|off in the config file (on by default, see "
                 "man borders)", arguments[i]);
    }
    else if (active_only_parse_argument(arguments[i], &active_only)) {
      if (global_controls) {
        settings->active_only = active_only;
        update_mask |= BORDER_UPDATE_MASK_RECREATE_ALL;
      }
    }
#if ADAPTIVE_COLOR_ENABLED
    else if (strcmp(arguments[i], "adaptive_color=active") == 0) {
      if (global_controls) {
        settings->adaptive_color = ADAPTIVE_COLOR_MODE_ACTIVE;
        update_mask |= BORDER_UPDATE_MASK_ADAPTIVE;
      }
    }
    else if (strcmp(arguments[i], "adaptive_color=focus") == 0) {
      if (global_controls) {
        settings->adaptive_color = ADAPTIVE_COLOR_MODE_FOCUS;
        update_mask |= BORDER_UPDATE_MASK_ADAPTIVE;
      }
    }
#else
    else if (strcmp(arguments[i], "adaptive_color=active") == 0
             || strcmp(arguments[i], "adaptive_color=focus") == 0) {
      // See ADAPTIVE_COLOR_ENABLED in adaptive_color.h for the reason.
      parse_warn('!', "'%s' is disabled (see man borders)", arguments[i]);
    }
#endif
    else if (strcmp(arguments[i], "adaptive_color=off") == 0) {
      if (global_controls) {
        settings->adaptive_color = ADAPTIVE_COLOR_MODE_OFF;
        update_mask |= BORDER_UPDATE_MASK_ADAPTIVE;
      }
    }
    else if (mode_option_split(arguments[i], NULL, NULL)) {
      // dark:<option> / light:<option> is only checked here; the message
      // handler stores it and applies it while that mode is active.
      const char* option = NULL;
      mode_option_split(arguments[i], NULL, &option);
      if (!global_controls) {
        // not for a single window
      } else if (!mode_option_is_allowed(option)) {
        parse_warn('?', "'%s' cannot depend on dark or light mode", option);
      } else {
        struct settings check = *settings;
        char* inner = (char*)option;
        if (parse_settings_internal(&check, 1, &inner, true)) {
          update_mask |= BORDER_UPDATE_MASK_SETTING;
        }
      }
    }
    else if (strncmp(arguments[i], APP_OPTION_PREFIX,
                     strlen(APP_OPTION_PREFIX)) == 0) {
      // app:<name>:<option> is only checked here; the message handler stores
      // it and applies it to the windows of that application.
      char app[APP_NAME_MAX];
      const char* option = NULL;
      if (!global_controls) {
        // not for a single window
      } else if (!app_option_split(arguments[i], app, sizeof(app), &option)) {
        parse_warn('?', "Invalid application rule '%s' (expected "
                   "app:<name>:<option>)", arguments[i]);
      } else if (!mode_option_is_allowed(option)) {
        parse_warn('?', "'%s' cannot be set per application", option);
      } else {
        struct settings check = *settings;
        char* inner = (char*)option;
        if (parse_settings_internal(&check, 1, &inner, true)) {
          update_mask |= BORDER_UPDATE_MASK_SETTING;
        }
      }
    }
    else if (strcmp(arguments[i], "reset") == 0) {
      // Resetting to the defaults happens in the message handler, which owns
      // the default settings and the per-window overrides.
      if (global_controls) {
        update_mask |= BORDER_UPDATE_MASK_RECREATE_ALL
                       | BORDER_UPDATE_MASK_ADAPTIVE;
      }
    }
    else if (str_starts_with(arguments[i], "apply-to=")) {
      uint32_t apply_to = 0;
      if (global_controls
          && parse_u32_argument(arguments[i], "apply-to=", &apply_to)
          && apply_to > 0) {
        settings->apply_to = apply_to;
        update_mask |= BORDER_UPDATE_MASK_SETTING;
      } else if (global_controls) {
        parse_warn('?', "Invalid argument '%s'", arguments[i]);
      }
    }
    else {
      parse_warn('?', "Invalid argument '%s'", arguments[i]);
    }
  }
  return update_mask;
}

bool parse_color_value(const char* value, struct color_style* style) {
  if (!value || !style) return false;
  // parse_color expects the text after the option name, i.e. "=<color>".
  size_t size = strlen(value) + 2;
  char* token = malloc(size);
  if (!token) return false;
  snprintf(token, size, "=%s", value);
  bool parsed = parse_color(style, token, false);
  free(token);
  return parsed;
}

uint32_t parse_settings(struct settings* settings, int count, char** arguments) {
  return parse_settings_internal(settings, count, arguments, true);
}

uint32_t parse_settings_override(struct settings* settings,
                                 int count,
                                 char** arguments) {
  return parse_settings_internal(settings, count, arguments, false);
}

bool parse_settings_contains_global_filter(int count, char** arguments) {
  static char blacklist[] = "blacklist=";
  static char whitelist[] = "whitelist=";
  if (count <= 0 || !arguments) return false;
  for (int i = 0; i < count; ++i) {
    if (str_starts_with(arguments[i], blacklist)
        || str_starts_with(arguments[i], whitelist)) {
      return true;
    }
  }
  return false;
}

bool parse_settings_contains_global_control(int count, char** arguments) {
  if (parse_settings_contains_global_filter(count, arguments)) return true;
  if (count <= 0 || !arguments) return false;

  for (int i = 0; i < count; ++i) {
    bool enabled = false;
    if (arguments[i] && strcmp(arguments[i], "reset") == 0) return true;
    if (arguments[i] && (strcmp(arguments[i], "flash") == 0
                         || strncmp(arguments[i], "flash=", 6) == 0)) {
      return true;
    }
    if (mode_option_split(arguments[i], NULL, NULL)) return true;
    if (arguments[i]
        && strncmp(arguments[i], APP_OPTION_PREFIX,
                   strlen(APP_OPTION_PREFIX)) == 0) {
      return true;
    }
    if (active_only_parse_argument(arguments[i], &enabled)) return true;
    if (arguments[i]
        && str_starts_with(arguments[i], "adaptive_color=")) return true;
  }
  return false;
}

uint32_t parse_settings_apply_target(int count, char** arguments) {
  uint32_t apply_to = 0;
  if (count <= 0 || !arguments) return apply_to;
  for (int i = 0; i < count; ++i) {
    if (!arguments[i]) continue;
    uint32_t candidate = 0;
    if (parse_u32_argument(arguments[i], "apply-to=", &candidate)
        && candidate > 0) {
      apply_to = candidate;
    }
  }
  return apply_to;
}

bool parse_settings_scope_is_valid(int count, char** arguments) {
  if (count <= 0 || !arguments) return true;

  bool apply_target_present = false;
  for (int i = 0; i < count; ++i) {
    if (!arguments[i]
        || !str_starts_with(arguments[i], "apply-to=")) {
      continue;
    }

    uint32_t target = 0;
    if (apply_target_present
        || !parse_u32_argument(arguments[i], "apply-to=", &target)
        || target == 0) {
      return false;
    }
    apply_target_present = true;
  }

  return !apply_target_present
         || !parse_settings_contains_global_control(count, arguments);
}
