// Tests the theme list rows (folders, sorting, navigation) and the names
// with subfolders.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/config_file.h"
#include "../src/theme_list.h"

int main(void) {
  // Names with subfolders stay inside the themes folder.
  assert(config_theme_reference_is_valid("neon"));
  assert(config_theme_reference_is_valid("hacker/gibson"));
  assert(config_theme_reference_is_valid("retro/crt/amber"));
  assert(!config_theme_reference_is_valid("hacker/../../x"));
  assert(!config_theme_reference_is_valid("../x"));
  assert(!config_theme_reference_is_valid("hacker//gibson"));
  assert(!config_theme_reference_is_valid("hacker/"));
  assert(!config_theme_reference_is_valid(".hidden/x"));
  assert(!config_theme_reference_is_valid("hacker/.x"));

  char* names[] = { "matrix/red-pill", "neon", "hacker/gibson", "auto",
                    "hacker/acid-burn", "matrix/matrix" };
  int count = (int)(sizeof(names) / sizeof(names[0]));
  qsort(names, (size_t)count, sizeof(char*), theme_name_compare);
  assert(strcmp(names[0], "auto") == 0);
  assert(strcmp(names[1], "neon") == 0);
  assert(strcmp(names[2], "hacker/acid-burn") == 0);
  assert(strcmp(names[5], "matrix/red-pill") == 0);

  struct theme_row rows[12];
  int row_count = theme_rows_build(names, count, rows);
  // auto, neon, hacker/, acid-burn, gibson, matrix/, matrix, red-pill
  assert(row_count == 8);
  assert(rows[0].kind == THEME_ROW_THEME && rows[0].depth == 0);
  assert(rows[2].kind == THEME_ROW_FOLDER);
  assert(rows[2].label_length == 6 && strncmp(rows[2].label, "hacker", 6) == 0);
  assert(rows[3].kind == THEME_ROW_THEME && rows[3].depth == 1);
  assert(strncmp(rows[3].label, "acid-burn", rows[3].label_length) == 0);
  assert(rows[5].kind == THEME_ROW_FOLDER);

  // Navigation skips folder headings and stops at the ends.
  assert(theme_rows_step(rows, row_count, 1, +1) == 3);
  assert(theme_rows_step(rows, row_count, 3, -1) == 1);
  assert(theme_rows_step(rows, row_count, 0, -1) == 0);
  assert(theme_rows_step(rows, row_count, 7, +1) == 7);
  assert(theme_rows_find(rows, row_count, names, "matrix/matrix") == 6);
  assert(theme_rows_find(rows, row_count, names, "missing") == 0);
  assert(theme_rows_find(rows, 0, names, "neon") == -1);

  puts("theme list tests passed");
  return 0;
}
