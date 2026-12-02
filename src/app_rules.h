#pragma once
// Rules per application: options that only apply to the windows of one
// application, written as "app:<name>:<option>" (in theme files through
// [app <name>] sections). <name> is the process name, the same as in
// blacklist and whitelist; it cannot contain ':'.
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define APP_OPTION_PREFIX "app:"
#define APP_NAME_MAX 256

// Splits "app:Terminal:width=3" into "Terminal" and "width=3". Returns false
// for other options and for a missing or too long name or option.
static inline bool app_option_split(const char* argument,
                                    char* name, size_t name_size,
                                    const char** option) {
  size_t prefix_length = strlen(APP_OPTION_PREFIX);
  if (!argument || strncmp(argument, APP_OPTION_PREFIX, prefix_length) != 0) {
    return false;
  }
  const char* name_start = argument + prefix_length;
  const char* separator = strchr(name_start, ':');
  if (!separator || separator == name_start || !separator[1]) return false;
  size_t length = (size_t)(separator - name_start);
  if (name && (length >= name_size)) return false;
  if (name) {
    memcpy(name, name_start, length);
    name[length] = '\0';
  }
  if (option) *option = separator + 1;
  return true;
}

struct settings;

// Forgets all rules (reset).
void app_rules_clear(void);

// Stores option for the application, replacing an earlier value of the same
// option. Returns false when out of memory.
bool app_rules_add(const char* app, const char* option);

// Applies the rules of the application on top of settings. Returns false
// when the application has no rules (settings is then unchanged).
bool app_rules_apply(const char* app, struct settings* settings);
