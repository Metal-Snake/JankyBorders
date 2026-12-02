#include "theme_picker.h"
#include "theme_list.h"
#include <curses.h>
#include <stdlib.h>
#include <string.h>

// The selection must rest this long before it is previewed, so holding an
// arrow key does not apply every theme on the way.
#define THEME_PICKER_PREVIEW_DELAY_MS 100

#define THEME_PICKER_KEY_ESCAPE 27
#define THEME_PICKER_KEY_CTRL_C 3

static void theme_picker_draw(const struct theme_row* rows, int row_count,
                              char** names, const char* current,
                              int selected, int* top, const char* status) {
  erase();
  int list_top = 2;
  int list_height = LINES - list_top - 2;
  if (list_height < 1) list_height = 1;

  // Keep the selected row visible.
  if (selected < *top) *top = selected;
  if (selected >= *top + list_height) *top = selected - list_height + 1;
  if (*top < 0) *top = 0;

  attron(A_BOLD);
  mvprintw(0, 0, "Themes (* = current)");
  attroff(A_BOLD);

  for (int line = 0; line < list_height && *top + line < row_count; ++line) {
    const struct theme_row* row = &rows[*top + line];
    int indent = 2 + row->depth * 2;
    if (row->kind == THEME_ROW_SECTION) {
      attron(A_BOLD | A_UNDERLINE);
      mvprintw(list_top + line, 0, "%.*s", (int)row->label_length,
               row->label);
      attroff(A_BOLD | A_UNDERLINE);
      continue;
    }
    if (row->kind == THEME_ROW_FOLDER) {
      attron(A_BOLD);
      mvprintw(list_top + line, indent, "%.*s/", (int)row->label_length,
               row->label);
      attroff(A_BOLD);
      continue;
    }
    bool is_current = current && strcmp(names[row->name_index], current) == 0;
    if (*top + line == selected) attron(A_REVERSE);
    mvprintw(list_top + line, indent, "%s %.*s ", is_current ? "*" : " ",
             (int)row->label_length, row->label);
    if (*top + line == selected) attroff(A_REVERSE);
  }

  mvprintw(LINES - 1, 0, "Up/Down select   Enter apply   Esc/q cancel   %s",
           status);
  refresh();
}

// Some terminals send cursor keys as "ESC [ A" or "ESC O A" even where
// ncurses expects the other form, so after an Escape the rest of such a
// sequence is read here. A lone Escape stays THEME_PICKER_KEY_ESCAPE.
static int theme_picker_read_escape_sequence(void) {
  timeout(0);
  int introducer = getch();
  int key = THEME_PICKER_KEY_ESCAPE;
  if (introducer == '[' || introducer == 'O') {
    int final = getch();
    switch (final) {
      case 'A': key = KEY_UP; break;
      case 'B': key = KEY_DOWN; break;
      case 'H': key = KEY_HOME; break;
      case 'F': key = KEY_END; break;
      case '5':
      case '6':
        // Page Up/Down: "ESC [ 5 ~" and "ESC [ 6 ~"
        if (getch() == '~') key = final == '5' ? KEY_PPAGE : KEY_NPAGE;
        break;
      default: break;
    }
  } else if (introducer != ERR) {
    ungetch(introducer);
  }
  timeout(THEME_PICKER_PREVIEW_DELAY_MS);
  return key;
}

int theme_picker_run(char** names, int count, int own_count,
                     const char* own_title, const char* builtin_title,
                     const char* current,
                     theme_preview_function preview, void* context) {
  struct theme_row* rows = calloc(THEME_ROWS_CAPACITY(count),
                                  sizeof(struct theme_row));
  if (!rows) return -2;
  int row_count = theme_rows_build_sections(names, count, own_count,
                                            own_title, builtin_title, rows);
  int selected = theme_rows_find(rows, row_count, names, current);
  if (selected < 0) {
    free(rows);
    return -2;
  }

  // A short Escape delay, so Esc cancels at once instead of after ~1 s.
  setenv("ESCDELAY", "25", 0);
  if (!initscr()) {
    free(rows);
    return -2;
  }
  // raw() delivers Ctrl+C as a key, so the terminal is always restored by
  // endwin() below instead of the process ending in the middle.
  raw();
  noecho();
  keypad(stdscr, TRUE);
  curs_set(0);
  timeout(THEME_PICKER_PREVIEW_DELAY_MS);

  int top = 0;
  int result = -1;
  bool preview_pending = false;
  const char* status = "";
  bool done = false;
  while (!done) {
    theme_picker_draw(rows, row_count, names, current, selected, &top,
                      status);
    int key = getch();
    if (key == THEME_PICKER_KEY_ESCAPE) key = theme_picker_read_escape_sequence();
    int page = LINES > 6 ? LINES - 6 : 1;
    int previous = selected;
    switch (key) {
      case ERR:
        // The selection has rested: show it.
        if (preview_pending) {
          preview_pending = false;
          bool shown = preview(names[rows[selected].name_index], context);
          status = shown ? "" : "(this theme cannot be shown)";
        }
        break;
      case KEY_UP:
      case 'k':
        selected = theme_rows_step(rows, row_count, selected, -1);
        break;
      case KEY_DOWN:
      case 'j':
        selected = theme_rows_step(rows, row_count, selected, +1);
        break;
      case KEY_PPAGE:
        for (int i = 0; i < page; ++i) {
          selected = theme_rows_step(rows, row_count, selected, -1);
        }
        break;
      case KEY_NPAGE:
        for (int i = 0; i < page; ++i) {
          selected = theme_rows_step(rows, row_count, selected, +1);
        }
        break;
      case KEY_HOME:
      case 'g':
        selected = theme_rows_find(rows, row_count, names, NULL);
        break;
      case KEY_END:
      case 'G':
        while (theme_rows_step(rows, row_count, selected, +1) != selected) {
          selected = theme_rows_step(rows, row_count, selected, +1);
        }
        break;
      case '\n':
      case '\r':
      case KEY_ENTER:
        result = rows[selected].name_index;
        done = true;
        break;
      case THEME_PICKER_KEY_ESCAPE:
      case THEME_PICKER_KEY_CTRL_C:
      case 'q':
        result = -1;
        done = true;
        break;
      default:
        break;  // KEY_RESIZE and other keys just redraw
    }
    if (selected != previous) {
      preview_pending = preview != NULL;
      status = "";
    }
  }

  endwin();
  free(rows);
  return result;
}
