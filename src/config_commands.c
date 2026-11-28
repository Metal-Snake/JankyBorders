#include "config_commands.h"
#include "config_file.h"
#include "config_convert.h"
#include "mode_options.h"
#include "mach.h"
#include "parse.h"
#include "misc/helpers.h"
#include <dirent.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern char** environ;
extern struct settings g_settings;

#define CONFIG_MAX_THEMES 512

// Builds the "<file name>:<line>" location used in warnings.
static void config_location(char* buffer,
                            size_t size,
                            const char* path,
                            int line_number) {
  const char* name = strrchr(path, '/');
  name = name ? name + 1 : path;
  snprintf(buffer, size, "%s:%d", name, line_number);
}

// Turns one line of an option list into an argument ("dark:" or "light:"
// in front for lines in those sections) and checks it against settings.
// Returns the argument (to be freed) or NULL for an unusable line; the
// parser has then already printed a warning naming the file and line.
static char* config_line_argument(const struct config_line* line,
                                  const char* path,
                                  struct settings* settings) {
  char location[PATH_MAX + 16];
  config_location(location, sizeof(location), path, line->line_number);

  if (line->section == CONFIG_SECTION_UNKNOWN_HEADER) {
    if (!g_parse_quiet) {
      printf("[?] Borders: %s: unknown section '%s' (only [dark] and [light] "
             "exist), its options are ignored\n", location, line->text);
    }
    return NULL;
  }
  if (line->section == CONFIG_SECTION_UNKNOWN) return NULL;

  // Loading a file always starts from the defaults, so "reset" is implied.
  if (strcmp(line->text, "reset") == 0) return NULL;
  // A file describes the whole appearance; per-window settings need window
  // ids that only exist at runtime.
  if (strncmp(line->text, "apply-to=", strlen("apply-to=")) == 0) {
    if (!g_parse_quiet) {
      printf("[?] Borders: %s: apply-to is not supported in files\n",
             location);
    }
    return NULL;
  }

  const char* prefix = line->section == CONFIG_SECTION_DARK
                       ? MODE_OPTION_DARK_PREFIX
                       : line->section == CONFIG_SECTION_LIGHT
                         ? MODE_OPTION_LIGHT_PREFIX
                         : "";
  size_t size = strlen(prefix) + strlen(line->text) + 1;
  char* argument = malloc(size);
  if (!argument) return NULL;
  snprintf(argument, size, "%s%s", prefix, line->text);

  g_parse_warning_context = location;
  uint32_t mask = parse_settings(settings, 1, &argument);
  g_parse_warning_context = NULL;
  if (!mask) {
    free(argument);
    return NULL;
  }
  return argument;
}

int config_collect_options(const char* path,
                           const char* text,
                           char*** arguments) {
  *arguments = NULL;
  char* copy = strdup(text);
  struct config_line* lines = calloc(CONFIG_FILE_MAX_LINES,
                                     sizeof(struct config_line));
  if (!copy || !lines) {
    free(copy);
    free(lines);
    return 0;
  }
  bool truncated = false;
  int count = config_text_split_checked(copy, lines, CONFIG_FILE_MAX_LINES,
                                        &truncated);
  if (truncated && !g_parse_quiet) {
    const char* name = strrchr(path, '/');
    printf("[?] Borders: %s: only the first %d options are used\n",
           name ? name + 1 : path, CONFIG_FILE_MAX_LINES);
  }

  char** collected = calloc((size_t)count + 1, sizeof(char*));
  int collected_count = 0;
  struct settings check_settings = g_settings;
  for (int i = 0; collected && i < count; ++i) {
    char* argument = config_line_argument(&lines[i], path, &check_settings);
    if (argument) collected[collected_count++] = argument;
  }
  free(lines);
  free(copy);
  *arguments = collected;
  return collected_count;
}

void config_free_options(char** arguments, int count) {
  for (int i = 0; arguments && i < count; ++i) free(arguments[i]);
  free(arguments);
}

// Number of lines in an option list (comments and empty lines excluded).
static int config_count_lines(const char* text) {
  char* copy = strdup(text);
  if (!copy) return 0;
  struct config_line* lines = calloc(CONFIG_FILE_MAX_LINES,
                                     sizeof(struct config_line));
  if (!lines) {
    free(copy);
    return 0;
  }
  int count = config_text_split(copy, lines, CONFIG_FILE_MAX_LINES);
  free(lines);
  free(copy);
  return count;
}

static bool config_send(mach_port_t port, int count, char** arguments) {
  void* message = NULL;
  uint32_t length = 0;
  if (!mach_encode_arguments(count, arguments, &message, &length)) {
    return false;
  }
  bool sent = mach_send_message(port, message, length);
  free(message);
  return sent;
}

// Returns the command port of the running border service. When none is
// running, starts one in the background (detached from the terminal, with
// default settings and without reading bordersrc) and waits until it
// accepts commands.
static mach_port_t config_service_port(void) {
  mach_port_t port = mach_get_bs_port(BS_NAME);
  if (port) return port;

  char executable[PATH_MAX];
  uint32_t executable_size = sizeof(executable);
  if (_NSGetExecutablePath(executable, &executable_size) != 0) {
    return MACH_PORT_NULL;
  }

  posix_spawnattr_t attributes;
  posix_spawn_file_actions_t actions;
  posix_spawnattr_init(&attributes);
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSID);
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);

  char* arguments[] = { executable, BACKGROUND_SERVER_OPT, NULL };
  pid_t pid = 0;
  int result = posix_spawn(&pid,
                           executable,
                           &actions,
                           &attributes,
                           arguments,
                           environ     );
  posix_spawn_file_actions_destroy(&actions);
  posix_spawnattr_destroy(&attributes);
  if (result != 0) return MACH_PORT_NULL;

  // The new service registers its port during start-up; wait up to 5 s.
  for (int attempt = 0; attempt < 100; ++attempt) {
    usleep(50000);
    port = mach_get_bs_port(BS_NAME);
    if (port) return port;
  }
  return MACH_PORT_NULL;
}

// Resets the running instance and applies an option list. location_path
// names the file in warnings ("<file>:<line>").
static int config_apply_options(const char* location_path,
                                const char* options_text,
                                const char* given_path) {
  mach_port_t port = config_service_port();
  if (!port) {
    fprintf(stderr, "[!] Borders: could not start the border service\n");
    return EXIT_FAILURE;
  }

  // Check the lines here, so the warnings appear in the terminal, and send
  // reset plus all usable options (both modes) as one update.
  char** options = NULL;
  int option_count = config_collect_options(location_path, options_text,
                                            &options);
  char** arguments = calloc((size_t)option_count + 1, sizeof(char*));
  int status = EXIT_FAILURE;
  if (arguments) {
    arguments[0] = "reset";
    for (int i = 0; i < option_count; ++i) arguments[i + 1] = options[i];
    if (config_send(port, option_count + 1, arguments)) status = EXIT_SUCCESS;
  }
  free(arguments);
  config_free_options(options, option_count);
  mach_port_deallocate(mach_task_self(), port);
  if (status != EXIT_SUCCESS) {
    fprintf(stderr, "[!] Borders: failed to apply '%s'\n", given_path);
  }
  return status;
}

// Creates path and any missing parent directories (like mkdir -p).
// Returns false when a directory cannot be created.
static bool config_make_directories(const char* path) {
  char partial[PATH_MAX];
  if (snprintf(partial, sizeof(partial), "%s", path) >= (int)sizeof(partial)) {
    return false;
  }
  for (char* slash = partial + 1; *slash; ++slash) {
    if (*slash != '/') continue;
    *slash = '\0';
    if (mkdir(partial, 0755) != 0 && errno != EEXIST) return false;
    *slash = '/';
  }
  return mkdir(partial, 0755) == 0 || errno == EEXIST;
}

// <config>/borders: $XDG_CONFIG_HOME/borders when XDG_CONFIG_HOME is an
// absolute path, otherwise $HOME/.config/borders.
static bool config_directory(char* buffer, size_t size) {
  const char* xdg_config_home = getenv("XDG_CONFIG_HOME");
  int length;
  if (xdg_config_home && xdg_config_home[0] == '/') {
    length = snprintf(buffer, size, "%s/borders", xdg_config_home);
  } else {
    const char* home = getenv("HOME");
    if (!home || home[0] != '/') return false;
    length = snprintf(buffer, size, "%s/.config/borders", home);
  }
  return length > 0 && (size_t)length < size;
}

// Paths of the themes folder and of borders' settings file.
static bool config_theme_paths(char* themes_directory,
                               size_t themes_directory_size,
                               char* settings_file,
                               size_t settings_file_size) {
  char directory[PATH_MAX];
  if (!config_directory(directory, sizeof(directory))) return false;
  int themes_length = snprintf(themes_directory, themes_directory_size,
                               "%s/themes", directory);
  int settings_length = snprintf(settings_file, settings_file_size, "%s/%s",
                                 directory, CONFIG_SETTINGS_FILE);
  return themes_length > 0 && (size_t)themes_length < themes_directory_size
         && settings_length > 0
         && (size_t)settings_length < settings_file_size;
}

// Reports lines of the settings file that are not "key=value" with a known
// key. The settings are only read, so a wrong line is simply ignored.
static void config_check_settings(const char* path, const char* text) {
  char* copy = strdup(text);
  if (!copy) return;
  struct config_line* lines = calloc(CONFIG_FILE_MAX_LINES,
                                     sizeof(struct config_line));
  if (!lines) {
    free(copy);
    return;
  }
  int count = config_text_split(copy, lines, CONFIG_FILE_MAX_LINES);
  for (int i = 0; i < count; ++i) {
    char location[PATH_MAX + 16];
    config_location(location, sizeof(location), path, lines[i].line_number);
    const char* equals = strchr(lines[i].text, '=');
    if (!equals) {
      printf("[?] Borders: %s: expected key=value, got '%s'\n", location,
             lines[i].text);
    } else if (!config_setting_key_is_known(lines[i].text,
                                            (size_t)(equals - lines[i].text))) {
      printf("[?] Borders: %s: unknown setting '%.*s'\n", location,
             (int)(equals - lines[i].text), lines[i].text);
    }
  }
  free(lines);
  free(copy);
}

// Reads one value from the settings file. Returns false when it is not set.
static bool config_read_setting(const char* settings_file,
                                const char* key,
                                char* value,
                                size_t value_size,
                                bool check_settings) {
  char* text = config_file_read(settings_file, NULL);
  if (!text) return false;
  if (check_settings) config_check_settings(settings_file, text);
  bool found = config_text_get_value(text, key, value, value_size);
  free(text);
  return found;
}

// Reads the theme reference (name or absolute path) from the settings file.
// Returns false when no theme is set.
static bool config_read_theme(const char* settings_file,
                              char* reference,
                              size_t reference_size,
                              bool check_settings) {
  return config_read_setting(settings_file, CONFIG_KEY_THEME, reference,
                             reference_size, check_settings);
}

// The file_import setting; keep when it is missing or invalid.
static enum config_file_import config_read_file_import(
    const char* settings_file) {
  char value[32];
  enum config_file_import mode = CONFIG_FILE_IMPORT_KEEP;
  if (config_read_setting(settings_file, CONFIG_KEY_FILE_IMPORT, value,
                          sizeof(value), false)
      && !config_file_import_parse(value, &mode)) {
    printf("[?] Borders: %s: invalid %s '%s', using keep\n", settings_file,
           CONFIG_KEY_FILE_IMPORT, value);
    mode = CONFIG_FILE_IMPORT_KEEP;
  }
  return mode;
}

// Sets (or, with a NULL reference, removes) the theme in the settings file,
// keeping all other lines. The file is written next to its final name and
// renamed, so it is never half written. Returns false (after a message)
// when the file could not be written.
static bool config_write_theme(const char* settings_file,
                               const char* reference) {
  char directory[PATH_MAX];
  if (!config_directory(directory, sizeof(directory))
      || !config_make_directories(directory)) {
    fprintf(stderr, "[!] Borders: could not create the config directory for "
            "%s\n", settings_file);
    return false;
  }

  char* old_text = config_file_read(settings_file, NULL);
  char* new_text = config_text_set_value(old_text, CONFIG_KEY_THEME,
                                         reference);
  free(old_text);

  char temporary[PATH_MAX];
  snprintf(temporary, sizeof(temporary), "%s.%d.tmp", settings_file,
           getpid());
  FILE* file = new_text ? fopen(temporary, "w") : NULL;
  bool written = file && fputs(new_text, file) >= 0;
  if (file && fclose(file) != 0) written = false;
  bool updated = written && rename(temporary, settings_file) == 0;
  if (!updated) {
    unlink(temporary);
    fprintf(stderr, "[!] Borders: could not update %s, the theme is not "
            "remembered for the next start\n", settings_file);
  }
  free(new_text);
  return updated;
}

bool config_remembered_file(char* path, size_t path_size) {
  char themes_directory[PATH_MAX];
  char settings_file[PATH_MAX];
  char reference[PATH_MAX];
  if (!config_theme_paths(themes_directory, sizeof(themes_directory),
                          settings_file, sizeof(settings_file))
      || !config_read_theme(settings_file, reference, sizeof(reference),
                            true)) {
    return false;
  }

  if (!config_theme_reference_path(reference, themes_directory, path,
                                   path_size)
      || !file_exists(path)) {
    printf("[!] Borders: the theme '%s' set in %s does not exist\n",
           reference, settings_file);
    return false;
  }
  return true;
}

static int config_compare_names(const void* first, const void* second) {
  return strcmp(*(char* const*)first, *(char* const*)second);
}

static int config_list_themes(const char* themes_directory,
                              const char* settings_file) {
  char current[PATH_MAX];
  if (!config_read_theme(settings_file, current, sizeof(current), true)) {
    current[0] = '\0';
  }

  DIR* directory = opendir(themes_directory);
  if (!directory) {
    printf("No themes found. Put option files into %s\n", themes_directory);
  } else {
    char* names[CONFIG_MAX_THEMES];
    int count = 0;
    struct dirent* entry;
    while ((entry = readdir(directory)) && count < CONFIG_MAX_THEMES) {
      if (entry->d_name[0] == '.') continue;
      // Backups of converted scripts are not themes.
      size_t name_length = strlen(entry->d_name);
      if (name_length > 4
          && strcmp(entry->d_name + name_length - 4, ".bak") == 0) {
        continue;
      }
      char path[PATH_MAX];
      snprintf(path, sizeof(path), "%s/%s", themes_directory, entry->d_name);
      if (!file_exists(path)) continue;
      names[count] = strdup(entry->d_name);
      if (names[count]) count++;
    }
    closedir(directory);
    qsort(names, (size_t)count, sizeof(char*), config_compare_names);

    printf("Themes in %s (* = current):\n", themes_directory);
    for (int i = 0; i < count; ++i) {
      printf("  %s %s\n", strcmp(names[i], current) == 0 ? "*" : " ",
             names[i]);
      free(names[i]);
    }
  }

  if (current[0] == '/') printf("Current: %s\n", current);
  else if (!current[0]) printf("No theme set.\n");
  return EXIT_SUCCESS;
}

// Reads path as an option list. A script in the old (upstream) format is
// converted in memory and *was_script is set; scripts are never run.
// Returns the option text (to be freed by the caller) or NULL after
// printing why the file cannot be used. Nothing is changed here.
static char* config_read_options(const char* path,
                                 const char* given_path,
                                 bool* was_script) {
  *was_script = false;
  struct stat info;
  if (stat(path, &info) != 0) {
    fprintf(stderr, "[!] Borders: cannot read '%s'\n", given_path);
    return NULL;
  }
  if (S_ISDIR(info.st_mode)) {
    fprintf(stderr, "[!] Borders: '%s' is a directory, not a configuration "
            "file\n", given_path);
    return NULL;
  }

  enum config_read_status status;
  char* text = config_file_read(path, &status);
  if (!text) {
    const char* reason = status == CONFIG_READ_TOO_LARGE
                         ? "is too large for a configuration file"
                         : status == CONFIG_READ_BINARY
                           ? "is not a text file"
                           : "cannot be read";
    fprintf(stderr, "[!] Borders: '%s' %s; nothing was changed\n",
            given_path, reason);
    return NULL;
  }
  if (!config_text_is_script(text)) return text;

  char error[256];
  const char* name = strrchr(path, '/');
  char* converted = config_convert_script(text, name ? name + 1 : path,
                                          error, sizeof(error));
  free(text);
  if (!converted) {
    fprintf(stderr, "[!] Borders: '%s' is a script in the old format that "
            "cannot be converted (%s); nothing was changed. Rewrite it as a "
            "list of options, see man borders.\n", given_path, error);
    return NULL;
  }
  *was_script = true;
  return converted;
}

// Like config_read_options, but also requires at least one valid option,
// unless the list is empty (an empty theme means "all defaults").
static char* config_check_file(const char* path,
                               const char* given_path,
                               bool* was_script) {
  char* options = config_read_options(path, given_path, was_script);
  if (!options) return NULL;

  int count = config_count_lines(options);
  char** collected = NULL;
  g_parse_quiet = true;
  int valid = config_collect_options(path, options, &collected);
  g_parse_quiet = false;
  config_free_options(collected, valid);

  if (count > 0 && valid == 0) {
    fprintf(stderr, "[!] Borders: '%s' contains no valid options; nothing "
            "was changed\n", given_path);
    free(options);
    return NULL;
  }
  return options;
}

// Writes text to path; the new content appears at once (written next to it
// and renamed).
static bool config_write_text(const char* path, const char* text) {
  char temporary[PATH_MAX];
  snprintf(temporary, sizeof(temporary), "%s.%d.tmp", path, getpid());
  FILE* file = fopen(temporary, "w");
  bool written = file && fputs(text, file) >= 0;
  if (file && fclose(file) != 0) written = false;
  if (!written || rename(temporary, path) != 0) {
    unlink(temporary);
    return false;
  }
  return true;
}

// True when the file exists and contains exactly text.
static bool config_file_contains(const char* path, const char* text) {
  char* content = config_file_read(path, NULL);
  bool equal = content && strcmp(content, text) == 0;
  free(content);
  return equal;
}

static bool config_files_equal(const char* first, const char* second);
static bool config_copy_file(const char* source, const char* destination);

// Converts the script at path in place: the original is kept as path.bak.
// Checks first that path.bak is free (or already holds this original).
static bool config_convert_in_place(const char* path, const char* options) {
  char backup[PATH_MAX];
  if (snprintf(backup, sizeof(backup), "%s.bak", path) >= (int)sizeof(backup)) {
    return false;
  }
  if (file_exists(backup) && !config_files_equal(path, backup)) {
    fprintf(stderr, "[!] Borders: '%s' is a script in the old format and "
            "would be converted, but %s already exists with a different "
            "content; nothing was changed\n", path, backup);
    return false;
  }
  if (!file_exists(backup) && !config_copy_file(path, backup)) {
    fprintf(stderr, "[!] Borders: could not save the original script as %s; "
            "nothing was changed\n", backup);
    return false;
  }
  if (!config_write_text(path, options)) {
    fprintf(stderr, "[!] Borders: could not write the converted %s; the "
            "original script is unchanged\n", path);
    return false;
  }
  printf("Converted %s from the old script format to a list of options.\n"
         "The original script is saved as %s\n", path, backup);
  return true;
}

// Writes the converted options of the script at path into the themes folder
// (for --copy/--move). The original script is never changed or moved.
static bool config_convert_into_themes(const char* path,
                                       const char* options,
                                       enum config_file_import mode,
                                       const char* themes_directory,
                                       char* destination,
                                       size_t destination_size) {
  const char* name = strrchr(path, '/') + 1;
  if (!config_theme_reference_is_valid(name)
      || snprintf(destination, destination_size, "%s/%s", themes_directory,
                  name) >= (int)destination_size) {
    fprintf(stderr, "[!] Borders: '%s' cannot be a theme name (it must not "
            "start with '.'); nothing was changed\n", name);
    return false;
  }
  if (!config_make_directories(themes_directory)) {
    fprintf(stderr, "[!] Borders: could not create %s; nothing was "
            "changed\n", themes_directory);
    return false;
  }

  if (file_exists(destination)) {
    if (!config_file_contains(destination, options)) {
      fprintf(stderr, "[!] Borders: %s already exists with a different "
              "content; nothing was changed. Rename the file or remove that "
              "theme first.\n", destination);
      return false;
    }
    printf("Converted %s from the old script format; %s already contains "
           "the same options, so it was not written again.\n", path,
           destination);
  } else if (!config_write_text(destination, options)) {
    fprintf(stderr, "[!] Borders: could not write %s\n", destination);
    return false;
  } else {
    printf("Converted %s from the old script format to a list of options "
           "and saved it as %s\n", path, destination);
  }
  printf(mode == CONFIG_FILE_IMPORT_MOVE
         ? "The original script was left in place at %s (converted, not "
           "moved)\n"
         : "The original script %s is unchanged\n", path);
  return true;
}

// Copies source to destination, which must not exist yet. Keeps the
// permission bits, so a script stays executable.
static bool config_copy_file(const char* source, const char* destination) {
  int input = open(source, O_RDONLY);
  if (input < 0) return false;
  struct stat info;
  if (fstat(input, &info) != 0) {
    close(input);
    return false;
  }
  int output = open(destination, O_WRONLY | O_CREAT | O_EXCL,
                    info.st_mode & 0777);
  if (output < 0) {
    close(input);
    return false;
  }

  bool copied = true;
  char buffer[16384];
  ssize_t length;
  while ((length = read(input, buffer, sizeof(buffer))) > 0) {
    if (write(output, buffer, (size_t)length) != length) {
      copied = false;
      break;
    }
  }
  if (length < 0) copied = false;
  close(input);
  if (close(output) != 0) copied = false;
  if (!copied) unlink(destination);
  return copied;
}

// True when both files can be read and have the same content.
static bool config_files_equal(const char* first, const char* second) {
  char* first_text = config_file_read(first, NULL);
  char* second_text = config_file_read(second, NULL);
  bool equal = first_text && second_text
               && strcmp(first_text, second_text) == 0;
  free(first_text);
  free(second_text);
  return equal;
}

// Copies or moves path into the themes folder and reports what happened.
// On success destination holds the new path of the theme.
static bool config_import_file(const char* path,
                               enum config_file_import mode,
                               const char* themes_directory,
                               char* destination,
                               size_t destination_size) {
  const char* name = strrchr(path, '/') + 1;
  if (!config_theme_reference_is_valid(name)) {
    fprintf(stderr, "[!] Borders: '%s' cannot be a theme name (it must not "
            "start with '.')\n", name);
    return false;
  }
  if (snprintf(destination, destination_size, "%s/%s", themes_directory,
               name) >= (int)destination_size) {
    return false;
  }
  if (!config_make_directories(themes_directory)) {
    fprintf(stderr, "[!] Borders: could not create %s; nothing was "
            "changed\n", themes_directory);
    return false;
  }

  bool move = mode == CONFIG_FILE_IMPORT_MOVE;
  if (file_exists(destination)) {
    if (!config_files_equal(path, destination)) {
      fprintf(stderr, "[!] Borders: %s already exists with a different "
              "content; nothing was %s. Rename the file or remove that "
              "theme first.\n", destination, move ? "moved" : "copied");
      return false;
    }
    if (move) {
      unlink(path);
      printf("Moved %s to %s (an identical theme was already there, the "
             "original was removed)\n", path, destination);
    } else {
      printf("Not copied: %s already contains the same theme\n",
             destination);
    }
    return true;
  }

  if (move) {
    // rename only works within one volume; otherwise copy and delete.
    bool moved = rename(path, destination) == 0
                 || (errno == EXDEV && config_copy_file(path, destination)
                     && unlink(path) == 0);
    if (!moved) {
      fprintf(stderr, "[!] Borders: could not move %s to %s\n", path,
              destination);
      return false;
    }
    printf("Moved %s to %s\n", path, destination);
  } else {
    if (!config_copy_file(path, destination)) {
      fprintf(stderr, "[!] Borders: could not copy %s to %s\n", path,
              destination);
      return false;
    }
    printf("Copied %s to %s\n", path, destination);
  }
  return true;
}

int config_command_file(const char* given_path, int import_override) {
  char path[PATH_MAX];
  if (!realpath(given_path, path)) {
    fprintf(stderr, "[!] Borders: cannot read '%s'\n", given_path);
    return EXIT_FAILURE;
  }
  // The path is stored as one line in the config file.
  if (strpbrk(path, "\r\n")) {
    fprintf(stderr, "[!] Borders: file names with line breaks are not "
            "supported; nothing was changed\n");
    return EXIT_FAILURE;
  }
  bool was_script = false;
  char* options = config_check_file(path, given_path, &was_script);
  if (!options) return EXIT_FAILURE;

  char themes_directory[PATH_MAX];
  char settings_file[PATH_MAX];
  if (!config_theme_paths(themes_directory, sizeof(themes_directory),
                          settings_file, sizeof(settings_file))) {
    fprintf(stderr, "[!] Borders: cannot determine the config directory\n");
    free(options);
    return EXIT_FAILURE;
  }

  // A file from the themes folder is remembered by its name, so the listing
  // marks it; nothing needs to be imported.
  char real_themes_directory[PATH_MAX];
  const char* name = strrchr(path, '/') + 1;
  size_t directory_length = (size_t)(name - 1 - path);
  bool in_themes = realpath(themes_directory, real_themes_directory)
                   && strlen(real_themes_directory) == directory_length
                   && strncmp(path, real_themes_directory,
                              directory_length) == 0
                   && config_theme_reference_is_valid(name);
  enum config_file_import mode =
      in_themes ? CONFIG_FILE_IMPORT_KEEP
      : import_override >= 0 ? (enum config_file_import)import_override
                             : config_read_file_import(settings_file);

  const char* theme_reference = in_themes ? name : path;
  char theme_path[PATH_MAX];
  snprintf(theme_path, sizeof(theme_path), "%s", path);
  bool ready;
  if (was_script && mode == CONFIG_FILE_IMPORT_KEEP) {
    ready = config_convert_in_place(path, options);
  } else if (was_script) {
    ready = config_convert_into_themes(path, options, mode, themes_directory,
                                       theme_path, sizeof(theme_path));
    theme_reference = name;
  } else if (mode == CONFIG_FILE_IMPORT_KEEP) {
    if (!in_themes) {
      printf("Kept %s in place (not copied into the themes folder)\n",
             path);
    }
    ready = true;
  } else {
    ready = config_import_file(path, mode, themes_directory, theme_path,
                               sizeof(theme_path));
    theme_reference = name;
  }

  int status = ready ? config_apply_options(theme_path, options, given_path)
                     : EXIT_FAILURE;
  if (status == EXIT_SUCCESS
      && !config_write_theme(settings_file, theme_reference)) {
    status = EXIT_FAILURE;
  }
  free(options);
  return status;
}

bool config_file_import_option(const char* argument,
                               enum config_file_import* mode) {
  if (!argument || !mode) return false;
  if (strcmp(argument, FILE_KEEP_OPT) == 0) *mode = CONFIG_FILE_IMPORT_KEEP;
  else if (strcmp(argument, FILE_COPY_OPT) == 0) *mode = CONFIG_FILE_IMPORT_COPY;
  else if (strcmp(argument, FILE_MOVE_OPT) == 0) *mode = CONFIG_FILE_IMPORT_MOVE;
  else return false;
  return true;
}

int config_command_theme(const char* name, int import_override) {
  char themes_directory[PATH_MAX];
  char settings_file[PATH_MAX];
  if (!config_theme_paths(themes_directory, sizeof(themes_directory),
                          settings_file, sizeof(settings_file))) {
    fprintf(stderr, "[!] Borders: cannot determine the config directory\n");
    return EXIT_FAILURE;
  }

  if (!name) return config_list_themes(themes_directory, settings_file);

  // --clear: forget the theme; use the deprecated bordersrc if there is one,
  // otherwise the defaults.
  if (strcmp(name, CLEAR_THEME_OPT) == 0) {
    // Check and apply first; the theme setting is only removed afterwards,
    // so a failure leaves everything as it was.
    int status;
    char bordersrc[PATH_MAX];
    if (find_config_file(bordersrc, sizeof(bordersrc), "borders",
                         "bordersrc")) {
      bool was_script = false;
      char* options = config_check_file(bordersrc, bordersrc, &was_script);
      if (!options) return EXIT_FAILURE;
      if (was_script) {
        printf("%s is a script in the old format; it was converted for this "
               "time only, the file is unchanged\n", bordersrc);
      }
      status = config_apply_options(bordersrc, options, bordersrc);
      free(options);
    } else {
      // No bordersrc: just return to the defaults.
      mach_port_t port = config_service_port();
      char* reset[] = { "reset" };
      bool sent = port && config_send(port, 1, reset);
      if (port) mach_port_deallocate(mach_task_self(), port);
      status = sent ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (status == EXIT_SUCCESS && !config_write_theme(settings_file, NULL)) {
      status = EXIT_FAILURE;
    }
    return status;
  }

  // An absolute path works like --file.
  if (name[0] == '/') return config_command_file(name, import_override);

  char theme_path[PATH_MAX];
  if (!config_theme_reference_is_valid(name)) {
    fprintf(stderr, "[!] Borders: invalid theme name '%s'\n", name);
    return EXIT_FAILURE;
  }
  if (!config_theme_reference_path(name, themes_directory, theme_path,
                                   sizeof(theme_path))
      || !file_exists(theme_path)) {
    fprintf(stderr,
            "[!] Borders: unknown theme '%s' (borders --theme lists them)\n",
            name);
    return EXIT_FAILURE;
  }
  bool was_script = false;
  char* options = config_check_file(theme_path, name, &was_script);
  if (!options) return EXIT_FAILURE;
  if (was_script && !config_convert_in_place(theme_path, options)) {
    free(options);
    return EXIT_FAILURE;
  }

  int status = config_apply_options(theme_path, options, name);
  if (status == EXIT_SUCCESS && !config_write_theme(settings_file, name)) {
    status = EXIT_FAILURE;
  }
  free(options);
  return status;
}
