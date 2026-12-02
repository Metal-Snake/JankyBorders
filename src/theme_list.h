#pragma once
// The rows of the theme list shown by borders theme: theme names (which
// may contain subfolders such as "hacker/gibson") grouped under a heading
// per folder. With built-in themes, the user's own themes come first under
// one section heading and the built-in ones under another. Pure functions,
// so they can be tested without a terminal.
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

enum theme_row_kind {
  THEME_ROW_SECTION,  // "Your themes ..." or "Built-in themes ..."
  THEME_ROW_FOLDER,   // a heading such as "hacker/"
  THEME_ROW_THEME,    // a selectable theme
};

struct theme_row {
  enum theme_row_kind kind;
  const char* label;  // section title, folder or the theme's own name
  size_t label_length;
  int depth;          // number of folders above the row
  int name_index;     // index into names for themes, -1 otherwise
};

// The most rows theme_rows_build_sections writes for count names.
#define THEME_ROWS_CAPACITY(count) ((size_t)(count) * 2 + 2)

// Sort order for theme names: themes directly in the themes folder first,
// then the folders in alphabetical order.
static inline int theme_name_compare(const void* first, const void* second) {
  const char* first_name = *(const char* const*)first;
  const char* second_name = *(const char* const*)second;
  bool first_nested = strchr(first_name, '/') != NULL;
  bool second_nested = strchr(second_name, '/') != NULL;
  if (first_nested != second_nested) return first_nested ? 1 : -1;
  return strcmp(first_name, second_name);
}

static inline size_t theme_folder_length(const char* name) {
  const char* slash = strrchr(name, '/');
  return slash ? (size_t)(slash - name) : 0;
}

static inline int theme_depth(const char* text, size_t length) {
  int depth = 0;
  for (size_t i = 0; i < length; ++i) depth += text[i] == '/';
  return depth;
}

// Built-in themes are named "builtin/<name>", so they never clash with the
// user's own themes; the list shows them without the prefix.
#define THEME_BUILTIN_PREFIX "builtin/"

// Builds the rows for names: the user's own themes names[0..own_count) and
// the built-in ones after them ("builtin/..."), each part sorted with
// theme_name_compare (the built-in ones by the name after the prefix). When
// there are built-in themes, own_title and builtin_title head the two parts
// (own_title only if there are own themes). Returns the number of rows
// written into rows (at most THEME_ROWS_CAPACITY(count)).
static inline int theme_rows_build_sections(char** names, int count,
                                            int own_count,
                                            const char* own_title,
                                            const char* builtin_title,
                                            struct theme_row* rows) {
  size_t prefix_length = strlen(THEME_BUILTIN_PREFIX);
  int row_count = 0;
  const char* previous_folder = "";
  size_t previous_length = 0;
  bool sections = own_count < count;
  for (int i = 0; i < count; ++i) {
    const char* title = !sections ? NULL
                        : i == 0 && own_count > 0 ? own_title
                        : i == own_count ? builtin_title
                        : NULL;
    if (title) {
      rows[row_count++] = (struct theme_row) {
        .kind = THEME_ROW_SECTION,
        .label = title,
        .label_length = strlen(title),
        .depth = 0,
        .name_index = -1,
      };
      // Folders start again in the new section.
      previous_folder = "";
      previous_length = 0;
    }
    // The name as shown: without "builtin/" in the built-in part.
    const char* shown = names[i];
    if (i >= own_count
        && strncmp(shown, THEME_BUILTIN_PREFIX, prefix_length) == 0) {
      shown += prefix_length;
    }
    size_t folder_length = theme_folder_length(shown);
    if (folder_length
        && (folder_length != previous_length
            || strncmp(shown, previous_folder, folder_length) != 0)) {
      rows[row_count++] = (struct theme_row) {
        .kind = THEME_ROW_FOLDER,
        .label = shown,
        .label_length = folder_length,
        .depth = theme_depth(shown, folder_length),
        .name_index = -1,
      };
    }
    previous_folder = shown;
    previous_length = folder_length;

    const char* own_name = folder_length ? shown + folder_length + 1 : shown;
    rows[row_count++] = (struct theme_row) {
      .kind = THEME_ROW_THEME,
      .label = own_name,
      .label_length = strlen(own_name),
      .depth = folder_length ? theme_depth(shown, folder_length) + 1 : 0,
      .name_index = i,
    };
  }
  return row_count;
}

// The rows for names without built-in themes.
static inline int theme_rows_build(char** names, int count,
                                   struct theme_row* rows) {
  return theme_rows_build_sections(names, count, count, NULL, NULL, rows);
}

// The next theme row from row in direction (+1 or -1), or row itself when
// there is none.
static inline int theme_rows_step(const struct theme_row* rows, int count,
                                  int row, int direction) {
  for (int next = row + direction; next >= 0 && next < count;
       next += direction) {
    if (rows[next].kind == THEME_ROW_THEME) return next;
  }
  return row;
}

// The row of the theme name, or the first theme row, or -1 without themes.
static inline int theme_rows_find(const struct theme_row* rows, int count,
                                  char** names, const char* name) {
  int first = -1;
  for (int row = 0; row < count; ++row) {
    if (rows[row].kind != THEME_ROW_THEME) continue;
    if (first < 0) first = row;
    if (name && strcmp(names[rows[row].name_index], name) == 0) return row;
  }
  return first;
}
