#pragma once
#include "border.h"

#define BORDER_UPDATE_MASK_ACTIVE   (1 << 0)
#define BORDER_UPDATE_MASK_INACTIVE (1 << 1)
#define BORDER_UPDATE_MASK_ALL      (BORDER_UPDATE_MASK_ACTIVE \
                                     | BORDER_UPDATE_MASK_INACTIVE)

#define BORDER_UPDATE_MASK_RECREATE_ALL (1 << 2)
#define BORDER_UPDATE_MASK_SETTING  (1 << 3)
#define BORDER_UPDATE_MASK_ADAPTIVE (1 << 4)


// Optional location shown in warnings, e.g. "neon:3" while a configuration
// file is parsed. NULL for options from the command line.
extern const char* g_parse_warning_context;
// Suppresses those warnings, e.g. while a file is only being checked.
extern bool g_parse_quiet;

// Parses one colour as written after "active_color=" (solid, glow or
// gradient, no per-edge colours). Warns and returns false when invalid.
bool parse_color_value(const char* value, struct color_style* style);

uint32_t parse_settings(struct settings* settings, int count, char** arguments);
uint32_t parse_settings_override(struct settings* settings,
                                 int count,
                                 char** arguments);
// Sets the blacklist (or whitelist) from a comma separated list of
// application names; an empty list switches it off. Returns false when
// memory runs out (the old list is kept).
bool parse_filter_list(bool blacklist, const char* value);
bool parse_settings_contains_global_control(int count, char** arguments);
uint32_t parse_settings_apply_target(int count, char** arguments);
bool parse_settings_scope_is_valid(int count, char** arguments);
