#pragma once
// Configuration files (bordersrc, themes, borders --file).
//
// Two formats are supported:
//
// - Option list: one option per line, exactly as on the command line, e.g.
//   "width=6.0". Empty lines and lines starting with '#' are ignored. A value
//   may be wrapped in double quotes (blacklist="Leader Key,CleanShot"), the
//   quotes are removed. borders reads these files itself.
//
// - Script: a shell script that calls borders itself, as in upstream
//   FelixKratz/JankyBorders. A file counts as a script when its first line
//   starts with "#!" or when it contains "borders" as a command word. Scripts
//   are executed.
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CONFIG_FILE_MAX_SIZE (64 * 1024)
#define CONFIG_FILE_MAX_LINES 1024

// Sections of a theme file: lines after "[dark]" or "[light]" only apply in
// that mode; lines before the first section apply in both.
enum config_section {
  CONFIG_SECTION_NONE,            // before any section header
  CONFIG_SECTION_DARK,            // after [dark]
  CONFIG_SECTION_LIGHT,           // after [light]
  CONFIG_SECTION_APP,             // after [app <name>, <name>]
  CONFIG_SECTION_UNKNOWN,         // after an unknown [header]
  CONFIG_SECTION_UNKNOWN_HEADER,  // the unknown header line itself
};

struct config_line {
  char* text;       // points into the buffer passed to config_text_split
  int line_number;  // 1-based line number in the file
  enum config_section section;
  // For CONFIG_SECTION_APP: the application names of the section, separated
  // by commas (points into the buffer).
  const char* section_names;
};

// True when the line (ignoring leading blanks) is a comment.
static inline bool config_line_is_comment(const char* line) {
  while (*line == ' ' || *line == '\t') line++;
  return *line == '#';
}

// True when word (length bytes) names the borders command: "borders" or a
// path ending in "/borders", e.g. /opt/homebrew/bin/borders.
static inline bool config_word_is_borders(const char* word, size_t length) {
  // "key=value" is an option or an assignment, never a command.
  if (memchr(word, '=', length)) return false;
  const size_t name_length = strlen("borders");
  if (length < name_length
      || strncmp(word + length - name_length, "borders", name_length) != 0) {
    return false;
  }
  return length == name_length || word[length - name_length - 1] == '/';
}

// True when the text calls borders as a command: as the first word of a
// line or after ';', '&' or '|' (an "exec" in front is skipped). Words in
// options such as "blacklist=Finder,borders" do not count.
static inline bool config_text_calls_borders(const char* text) {
  if (!text) return false;
  const char* line = text;
  while (*line) {
    const char* line_end = strchr(line, '\n');
    if (!line_end) line_end = line + strlen(line);

    if (!config_line_is_comment(line)) {
      const char* command = line;
      while (command < line_end) {
        // Skip blanks to the command word, and an "exec" before it.
        while (command < line_end && (*command == ' ' || *command == '\t')) {
          command++;
        }
        const char* word = command;
        while (command < line_end && !strchr(" \t;&|", *command)) command++;
        size_t length = (size_t)(command - word);
        if (length == 4 && strncmp(word, "exec", 4) == 0) continue;
        if (config_word_is_borders(word, length)) return true;

        // Continue after the next command separator on this line.
        while (command < line_end && !strchr(";&|", *command)) command++;
        while (command < line_end && strchr(";&|", *command)) command++;
      }
    }
    line = *line_end ? line_end + 1 : line_end;
  }
  return false;
}

// Decides whether a configuration text is a script (true) or an option list:
// it starts with "#!" or calls borders.
static inline bool config_text_is_script(const char* text) {
  if (!text) return false;
  if (text[0] == '#' && text[1] == '!') return true;
  return config_text_calls_borders(text);
}

// Splits an option list in place into its option lines. Leading and
// trailing blanks are removed, comments and empty lines are skipped, and a
// double-quoted value ("key=\"value\"") loses its quotes. Returns the number
// of lines stored in lines (at most max_lines).
static inline int config_text_split_checked(char* text,
                                            struct config_line* lines,
                                            int max_lines,
                                            bool* truncated);

static inline int config_text_split(char* text,
                                    struct config_line* lines,
                                    int max_lines) {
  return config_text_split_checked(text, lines, max_lines, NULL);
}

// Like config_text_split; *truncated (optional) tells whether option lines
// were left over because max_lines was reached.
static inline int config_text_split_checked(char* text,
                                            struct config_line* lines,
                                            int max_lines,
                                            bool* truncated) {
  if (truncated) *truncated = false;
  if (!text || !lines || max_lines <= 0) return 0;

  int count = 0;
  int line_number = 0;
  enum config_section section = CONFIG_SECTION_NONE;
  const char* section_names = NULL;
  char* cursor = text;
  while (cursor && count < max_lines) {
    line_number++;
    char* line = cursor;
    char* newline = strchr(cursor, '\n');
    if (newline) {
      *newline = '\0';
      cursor = newline + 1;
    } else {
      cursor = NULL;
    }

    // Trim blanks and a Windows line ending.
    while (*line == ' ' || *line == '\t') line++;
    size_t length = strlen(line);
    while (length > 0 && (line[length - 1] == ' ' || line[length - 1] == '\t'
                          || line[length - 1] == '\r')) {
      line[--length] = '\0';
    }
    if (length == 0 || line[0] == '#') continue;

    // Section headers: [dark], [light]; anything else in brackets is
    // reported once and its lines are ignored.
    if (line[0] == '[' && line[length - 1] == ']') {
      if (strcmp(line, "[dark]") == 0) {
        section = CONFIG_SECTION_DARK;
        continue;
      }
      if (strcmp(line, "[light]") == 0) {
        section = CONFIG_SECTION_LIGHT;
        continue;
      }
      // [app Terminal, iTerm2]
      if (strncmp(line, "[app ", 5) == 0) {
        char* names = line + 5;
        line[length - 1] = '\0';
        while (*names == ' ' || *names == '\t') names++;
        if (*names) {
          section = CONFIG_SECTION_APP;
          section_names = names;
          continue;
        }
        line[length - 1] = ']';
      }
      section = CONFIG_SECTION_UNKNOWN;
      lines[count].text = line;
      lines[count].line_number = line_number;
      lines[count].section = CONFIG_SECTION_UNKNOWN_HEADER;
      count++;
      continue;
    }

    // key="value" -> key=value
    char* equals = strchr(line, '=');
    if (equals && equals[1] == '"' && length >= 2 && line[length - 1] == '"'
        && line + length - 1 > equals + 1) {
      memmove(equals + 1, equals + 2, (size_t)(line + length - 1 - (equals + 2)));
      line[length - 2] = '\0';
    }

    lines[count].text = line;
    lines[count].line_number = line_number;
    lines[count].section = section;
    lines[count].section_names =
        section == CONFIG_SECTION_APP ? section_names : NULL;
    count++;
  }
  // Anything left that is not empty or a comment was cut off.
  if (truncated && cursor) {
    for (char* rest = cursor; *rest; ++rest) {
      if (*rest == '#') {
        while (*rest && *rest != '\n') rest++;
        if (!*rest) break;
      } else if (*rest != ' ' && *rest != '\t' && *rest != '\r'
                 && *rest != '\n') {
        *truncated = true;
        break;
      }
    }
  }
  return count;
}

// borders' own settings in <config>/borders, in the option-list format
// ("key=value" lines), see config_setting_key_is_known.
#define CONFIG_SETTINGS_FILE "config"
// The active theme: a name (a file in <config>/borders/themes) or an
// absolute path. Written by borders theme and --file.
#define CONFIG_KEY_THEME "theme"
// What --file does with a file outside the themes folder: keep, copy or move.
#define CONFIG_KEY_FILE_IMPORT "file_import"
// Whether the interactive borders theme list applies the selected theme
// at once (on, default) or only after Enter (off).
#define CONFIG_KEY_THEME_PREVIEW "theme_preview"
// borders flash: colour, number of blinks, length of one blink in ms.
#define CONFIG_KEY_FLASH_COLOR "flash_color"
#define CONFIG_KEY_FLASH_COUNT "flash_count"
#define CONFIG_KEY_FLASH_BLINK_MS "flash_blink_ms"
// Whether the themes installed with borders are listed and usable (on,
// default) or only the user's own (off).
#define CONFIG_KEY_BUILTIN_THEMES "builtin_themes"
// Applications without a border, or the only ones with one (comma
// separated process names; empty or missing: off).
#define CONFIG_KEY_BLACKLIST "blacklist"
#define CONFIG_KEY_WHITELIST "whitelist"
// Whether borders uses the accessibility API (on, default) or not (off).
#define CONFIG_KEY_A11Y "a11y"
// Whether the service asks for the Accessibility permission at start-up
// while it is missing (on, default) or never (off).
#define CONFIG_KEY_A11Y_PROMPT "a11y_prompt"
// Written by borders: the program file it last asked the permission for,
// so it asks once per program file (that is, once per update).
#define CONFIG_KEY_A11Y_ASKED "a11y_asked"

enum config_file_import {
  CONFIG_FILE_IMPORT_KEEP,  // use the file where it is (default)
  CONFIG_FILE_IMPORT_COPY,  // copy it into the themes folder
  CONFIG_FILE_IMPORT_MOVE,  // move it into the themes folder
};

// True for keys that the settings file may contain.
static inline bool config_setting_key_is_known(const char* key,
                                               size_t key_length) {
  const char* known[] = { CONFIG_KEY_THEME, CONFIG_KEY_FILE_IMPORT,
                          CONFIG_KEY_THEME_PREVIEW, CONFIG_KEY_FLASH_COLOR,
                          CONFIG_KEY_FLASH_COUNT, CONFIG_KEY_FLASH_BLINK_MS,
                          CONFIG_KEY_BUILTIN_THEMES,
                          CONFIG_KEY_BLACKLIST, CONFIG_KEY_WHITELIST,
                          CONFIG_KEY_A11Y, CONFIG_KEY_A11Y_PROMPT,
                          CONFIG_KEY_A11Y_ASKED };
  for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); ++i) {
    if (key_length == strlen(known[i])
        && strncmp(key, known[i], key_length) == 0) {
      return true;
    }
  }
  return false;
}

// Parses "keep", "copy" or "move". Returns false for anything else.
static inline bool config_file_import_parse(const char* value,
                                            enum config_file_import* mode) {
  if (!value || !mode) return false;
  if (strcmp(value, "keep") == 0) *mode = CONFIG_FILE_IMPORT_KEEP;
  else if (strcmp(value, "copy") == 0) *mode = CONFIG_FILE_IMPORT_COPY;
  else if (strcmp(value, "move") == 0) *mode = CONFIG_FILE_IMPORT_MOVE;
  else return false;
  return true;
}

// Finds "key=value" in a settings text and copies the value (without
// surrounding double quotes). Returns false when the key is missing or its
// value is empty or does not fit. The last occurrence wins.
static inline bool config_text_get_value(const char* text,
                                         const char* key,
                                         char* value,
                                         size_t value_size) {
  if (!text || !key || !value || !value_size) return false;
  size_t key_length = strlen(key);
  bool found = false;

  const char* line = text;
  while (*line) {
    const char* line_end = strchr(line, '\n');
    if (!line_end) line_end = line + strlen(line);

    const char* start = line;
    while (start < line_end && (*start == ' ' || *start == '\t')) start++;
    if (start + key_length < line_end
        && strncmp(start, key, key_length) == 0
        && start[key_length] == '=') {
      const char* value_start = start + key_length + 1;
      const char* value_end = line_end;
      while (value_end > value_start
             && (value_end[-1] == ' ' || value_end[-1] == '\t'
                 || value_end[-1] == '\r')) {
        value_end--;
      }
      if (value_end - value_start >= 2 && *value_start == '"'
          && value_end[-1] == '"') {
        value_start++;
        value_end--;
      }
      size_t length = (size_t)(value_end - value_start);
      if (length > 0 && length < value_size) {
        memcpy(value, value_start, length);
        value[length] = '\0';
        found = true;
      }
    }
    line = *line_end ? line_end + 1 : line_end;
  }
  return found;
}

// Returns a new text (to be freed by the caller) in which every "key=..."
// line is replaced by "key=value", keeping all other lines and comments.
// Without such a line, "key=value" is appended. A NULL value removes the
// key. Returns NULL when out of memory.
static inline char* config_text_set_value(const char* text,
                                          const char* key,
                                          const char* value) {
  if (!text) text = "";
  size_t key_length = strlen(key);
  size_t new_line_length = value ? key_length + 1 + strlen(value) + 1 : 0;
  size_t capacity = strlen(text) + new_line_length + 2;
  char* result = malloc(capacity);
  if (!result) return NULL;

  char* output = result;
  bool written = false;
  const char* line = text;
  while (*line) {
    const char* line_end = strchr(line, '\n');
    const char* next = line_end ? line_end + 1 : line + strlen(line);
    if (!line_end) line_end = next;

    const char* start = line;
    while (start < line_end && (*start == ' ' || *start == '\t')) start++;
    bool is_key = start + key_length < line_end
                  && strncmp(start, key, key_length) == 0
                  && start[key_length] == '=';
    if (is_key) {
      // Replace the first occurrence, drop any further ones.
      if (value && !written) {
        output += snprintf(output, capacity - (size_t)(output - result),
                           "%s=%s\n", key, value);
        written = true;
      }
    } else {
      size_t length = (size_t)(line_end - line);
      memcpy(output, line, length);
      output += length;
      *output++ = '\n';
    }
    line = next;
  }
  if (value && !written) {
    output += snprintf(output, capacity - (size_t)(output - result),
                       "%s=%s\n", key, value);
  }
  *output = '\0';
  return result;
}

// A theme reference is valid as a name (no '/', not starting with '.') or as
// an absolute path.
// A theme name may contain subfolders of the themes folder ("hacker/gibson");
// no part may be empty or start with '.', so it cannot leave the folder.
static inline bool config_theme_reference_is_valid(const char* reference) {
  if (!reference || !*reference) return false;
  // Stored as one line in the settings file.
  if (strpbrk(reference, "\r\n")) return false;
  if (reference[0] == '/') return true;

  const char* part = reference;
  while (true) {
    const char* slash = strchr(part, '/');
    size_t length = slash ? (size_t)(slash - part) : strlen(part);
    if (length == 0 || part[0] == '.') return false;
    if (!slash) return true;
    part = slash + 1;
  }
}

// Turns a theme reference into the path of its file: an absolute path is
// used as it is, a name is looked up in themes_directory. Returns false for
// an invalid reference or when the result does not fit.
static inline bool config_theme_reference_path(const char* reference,
                                               const char* themes_directory,
                                               char* path,
                                               size_t path_size) {
  if (!config_theme_reference_is_valid(reference) || !path || !path_size) {
    return false;
  }
  int length = reference[0] == '/'
               ? snprintf(path, path_size, "%s", reference)
               : snprintf(path, path_size, "%s/%s", themes_directory,
                          reference);
  return length > 0 && (size_t)length < path_size;
}

enum config_read_status {
  CONFIG_READ_OK,
  CONFIG_READ_FAILED,     // missing, unreadable or out of memory
  CONFIG_READ_TOO_LARGE,  // larger than CONFIG_FILE_MAX_SIZE
  CONFIG_READ_BINARY,     // contains NUL bytes, so it is not a text file
};

// Reads a whole configuration file into a new zero-terminated buffer that
// the caller frees. Returns NULL when the file cannot be read, is larger
// than CONFIG_FILE_MAX_SIZE or is not a text file; status (optional) says
// which.
static inline char* config_file_read(const char* path,
                                     enum config_read_status* status) {
  if (status) *status = CONFIG_READ_FAILED;
  FILE* file = fopen(path, "r");
  if (!file) return NULL;

  char* buffer = malloc(CONFIG_FILE_MAX_SIZE + 1);
  if (!buffer) {
    fclose(file);
    return NULL;
  }
  size_t length = fread(buffer, 1, CONFIG_FILE_MAX_SIZE + 1, file);
  bool read_error = ferror(file);
  fclose(file);
  if (read_error || length > CONFIG_FILE_MAX_SIZE
      || memchr(buffer, '\0', length)) {
    if (status && !read_error) {
      *status = length > CONFIG_FILE_MAX_SIZE ? CONFIG_READ_TOO_LARGE
                                              : CONFIG_READ_BINARY;
    }
    free(buffer);
    return NULL;
  }
  buffer[length] = '\0';
  if (status) *status = CONFIG_READ_OK;
  return buffer;
}
