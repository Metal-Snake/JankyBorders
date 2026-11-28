#pragma once
#include <stdbool.h>
#include "border.h"

// Command line option that loads a configuration file: borders --file <path>
#define FILE_OPT "--file"
// Command line option that loads a theme: borders --theme [<name>]
#define THEME_OPT "--theme"
// Internal: start the border service with default settings and without
// reading bordersrc. Used by --file/--theme when no instance is running.
#define BACKGROUND_SERVER_OPT "--background-server"

// Applies the options of an option-list file to settings, line by line.
// Invalid lines are reported with "<file>:<line>" and skipped. Used when the
// border service starts with an option-list bordersrc. Returns the combined
// update mask of the applied lines.
uint32_t config_apply_option_file(const char* path,
                                  char* text,
                                  struct settings* settings);

// borders --file <path>: resets the running instance to the defaults and
// applies the file (starting the service in the background if needed).
int config_command_file(const char* path);

// borders --theme [<name>]: without a name, lists the themes in
// <config>/borders/themes; with a name, loads that theme like --file and
// remembers it by pointing bordersrc at it.
int config_command_theme(const char* name);
