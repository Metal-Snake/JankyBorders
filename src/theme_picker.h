#pragma once
#include <stdbool.h>

// Applies a theme for the preview, without remembering it. Returns false
// when the theme cannot be applied.
typedef bool (*theme_preview_function)(const char* name, void* context);

// Shows the themes as a list in the terminal (ncurses, full screen) and lets
// the user move through it with the arrow keys. With a preview function, the
// selected theme is applied after the selection has rested for a moment.
// names are the user's own themes (names[0..own_count)) followed by the
// built-in ones, each part sorted with theme_name_compare; own_title and
// builtin_title head the parts (see theme_rows_build_sections). current
// marks the remembered theme and is selected first.
//
// Returns the index of the theme chosen with Enter, -1 when the user
// cancelled (Esc, q, Ctrl+C), or -2 when the terminal could not be used.
int theme_picker_run(char** names, int count, int own_count,
                     const char* own_title, const char* builtin_title,
                     const char* current,
                     theme_preview_function preview, void* context);
