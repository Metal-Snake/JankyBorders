#pragma once
#include <stdbool.h>
#include "border.h"

// Command line option that loads a configuration file: borders --file <path>
#define FILE_OPT "--file"
// Command line option that loads a theme: borders --theme [<name>]
#define THEME_OPT "--theme"
// borders --theme --clear: forget the remembered theme, use bordersrc again
#define CLEAR_THEME_OPT "--clear"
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

// borders --file <path>: resets the running instance to the defaults,
// applies the file (starting the service in the background if needed) and
// remembers its absolute path in <config>/borders/current-theme.
int config_command_file(const char* path);

// borders --theme [<name>|<absolute path>|--clear]: without an argument,
// lists the themes in <config>/borders/themes; with a name, loads that theme
// like --file and remembers the name; with an absolute path, works like
// --file; with --clear, forgets the theme and loads bordersrc again.
int config_command_theme(const char* name);

// The file to use at start-up instead of bordersrc: the remembered theme, if
// there is one and its file exists. Warns when it is missing.
bool config_remembered_file(char* path, size_t path_size);
