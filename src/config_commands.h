#pragma once
#include <stdbool.h>
#include <mach/mach.h>
#include "border.h"
#include "config_file.h"
#include "windows.h"

// Command line option that loads a configuration file: borders --file <path>
#define FILE_OPT "--file"
// Short form of --file, as in kubectl -f or make -f
#define FILE_SHORT_OPT "-f"
// Command that loads a theme: borders theme [<name>]
#define THEME_OPT "theme"
// The old spelling of the theme command, still accepted
#define THEME_ALIAS_OPT "--theme"
// borders theme --clear: forget the remembered theme, use bordersrc again
#define CLEAR_THEME_OPT "--clear"
// Override the file_import setting for one --file call
#define FILE_KEEP_OPT "--keep"
#define FILE_COPY_OPT "--copy"
#define FILE_MOVE_OPT "--move"
// The interactive theme list without (or with) the live preview
#define NO_PREVIEW_OPT "--no-preview"
#define PREVIEW_OPT "--preview"
// Internal: start the border service with default settings and without
// reading bordersrc. Used by --file/theme when no instance is running.
#define BACKGROUND_SERVER_OPT "--background-server"

// Turns an option list into arguments: one per usable line, "dark:" or
// "light:" in front for lines in those sections. Invalid lines are reported
// with "<file>:<line>" and skipped. Returns the number of arguments; free
// them with config_free_options.
int config_collect_options(const char* path,
                           const char* text,
                           char*** arguments);
void config_free_options(char** arguments, int count);

// Sends a command (options) to the running service, with this program's
// version in front (see service_restart.h).
bool config_send_command(mach_port_t port, int count, char** arguments);

// borders --file <path>: resets the running instance to the defaults,
// applies the file (starting the service in the background if needed) and
// sets it as theme in <config>/borders/config: by name for a file from the
// themes folder, otherwise by absolute path.
//
// A file outside the themes folder is kept, copied or moved into it as set
// by file_import in the config file; import_override (a value of enum
// config_file_import, or -1 for the setting) overrides that for one call.
// What happened, and where the file went, is always printed.
int config_command_file(const char* path, int import_override);

// Recognises --keep, --copy and --move.
bool config_file_import_option(const char* argument,
                               enum config_file_import* mode);

// borders theme [<name>|<absolute path>|--clear]: without an argument,
// shows the themes - in a terminal as an interactive list with a live
// preview of the selection (preview_mode: 1 on, 0 off, -1 as set by
// theme_preview in the config file), otherwise as a plain list; with a
// name, loads that theme like --file and sets it as theme in
// <config>/borders/config; with an absolute path, works like --file; with
// --clear, removes the theme setting and loads the deprecated bordersrc (or
// the defaults) again.
int config_command_theme(const char* name, int import_override,
                         int preview_mode);

// The settings of borders flash from the config file (flash_color,
// flash_count, flash_blink_ms); defaults for missing or invalid values.
void config_read_flash_settings(struct flash_settings* flash);

// Longest blacklist or whitelist value read from the config file.
#define CONFIG_FILTER_MAX 4096

// The blacklist (or whitelist) of the config file: comma separated
// application names, empty when it is not set.
void config_read_filter(bool blacklist, char* value, size_t size);

// The a11y setting of the config file: whether borders uses the
// accessibility API (default on).
bool config_a11y_enabled(void);

// Whether the service should ask for the Accessibility permission: not
// when the config file says a11y_prompt=off, nor when it already asked for
// this program file (a11y_asked, the resolved path of the program, so an
// update asks again).
bool config_a11y_prompt_due(const char* program);

// Stores program as a11y_asked in the config file.
void config_a11y_prompt_remember(const char* program);

// Path of <config>/borders/config, the settings file of borders itself.
bool config_settings_file(char* path, size_t path_size);

// The file the appearance currently comes from: the theme set in the config
// file if its file exists, otherwise the deprecated bordersrc. No output.
bool config_active_file(char* path, size_t path_size);

// The file to use at start-up: the theme set in <config>/borders/config, if
// there is one and its file exists. Warns about a missing theme file and
// about unknown lines in the settings file.
bool config_remembered_file(char* path, size_t path_size);
