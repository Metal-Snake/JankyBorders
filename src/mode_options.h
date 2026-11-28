#pragma once
// Options that only apply in dark or in light mode, written as
// "dark:<option>" or "light:<option>" (on the command line, and in theme
// files through the [dark] and [light] sections).
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

enum appearance_mode {
  APPEARANCE_MODE_DARK = 0,
  APPEARANCE_MODE_LIGHT = 1,
  APPEARANCE_MODE_COUNT = 2,
};

#define MODE_OPTION_DARK_PREFIX "dark:"
#define MODE_OPTION_LIGHT_PREFIX "light:"

// Splits "dark:width=3" into the mode and "width=3". Returns false for an
// option without a mode prefix.
static inline bool mode_option_split(const char* argument,
                                     enum appearance_mode* mode,
                                     const char** option) {
  if (!argument) return false;
  size_t dark_length = strlen(MODE_OPTION_DARK_PREFIX);
  size_t light_length = strlen(MODE_OPTION_LIGHT_PREFIX);
  if (strncmp(argument, MODE_OPTION_DARK_PREFIX, dark_length) == 0) {
    if (mode) *mode = APPEARANCE_MODE_DARK;
    if (option) *option = argument + dark_length;
    return true;
  }
  if (strncmp(argument, MODE_OPTION_LIGHT_PREFIX, light_length) == 0) {
    if (mode) *mode = APPEARANCE_MODE_LIGHT;
    if (option) *option = argument + light_length;
    return true;
  }
  return false;
}

// Only appearance options may depend on the mode. Filters, active_only,
// hidpi and similar settings apply to both modes: switching them would
// recreate every border on each change of the mode.
static inline bool mode_option_is_allowed(const char* option) {
  static const char* allowed[] = {
    "style=", "width=", "active_color", "inactive_color", "background_color",
    "order=", "position=", "corner_fill=",
  };
  for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); ++i) {
    if (strncmp(option, allowed[i], strlen(allowed[i])) == 0) return true;
  }
  return false;
}

// The options stored for one mode, in the order they were given.
struct mode_options {
  char** options;
  int count;
  int capacity;
};

static inline bool mode_options_add(struct mode_options* list,
                                    const char* option) {
  if (list->count == list->capacity) {
    int capacity = list->capacity ? list->capacity * 2 : 16;
    char** grown = realloc(list->options, (size_t)capacity * sizeof(char*));
    if (!grown) return false;
    list->options = grown;
    list->capacity = capacity;
  }
  char* copy = strdup(option);
  if (!copy) return false;
  list->options[list->count++] = copy;
  return true;
}

static inline void mode_options_clear(struct mode_options* list) {
  for (int i = 0; i < list->count; ++i) free(list->options[i]);
  free(list->options);
  list->options = NULL;
  list->count = 0;
  list->capacity = 0;
}
