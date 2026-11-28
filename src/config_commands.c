#include "config_commands.h"
#include "config_file.h"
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

// Parses one option line into settings. Returns the update mask, which is 0
// for an unusable line; parse_settings has then already printed a warning
// that names the file and line.
static uint32_t config_apply_line(const struct config_line* line,
                                  const char* path,
                                  struct settings* settings) {
  char location[PATH_MAX + 16];
  config_location(location, sizeof(location), path, line->line_number);

  // Loading a file always starts from the defaults, so "reset" is implied.
  if (strcmp(line->text, "reset") == 0) return 0;
  // A file describes the whole appearance; per-window settings need window
  // ids that only exist at runtime.
  if (strncmp(line->text, "apply-to=", strlen("apply-to=")) == 0) {
    printf("[?] Borders: %s: apply-to is not supported in files\n", location);
    return 0;
  }

  g_parse_warning_context = location;
  char* argument = line->text;
  uint32_t mask = parse_settings(settings, 1, &argument);
  g_parse_warning_context = NULL;
  return mask;
}

uint32_t config_apply_option_file(const char* path,
                                  char* text,
                                  struct settings* settings) {
  struct config_line lines[CONFIG_FILE_MAX_LINES];
  int count = config_text_split(text, lines, CONFIG_FILE_MAX_LINES);
  uint32_t mask = 0;
  for (int i = 0; i < count; ++i) {
    mask |= config_apply_line(&lines[i], path, settings);
  }
  return mask;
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

// Resets the running instance and applies the file at path (an absolute,
// existing path). given_path is the name used in messages.
static int config_load_file(const char* path, const char* given_path) {
  bool too_large = false;
  char* text = config_file_read(path, &too_large);
  if (!text) {
    fprintf(stderr,
            too_large ? "[!] Borders: '%s' is too large\n"
                      : "[!] Borders: cannot read '%s'\n",
            given_path);
    return EXIT_FAILURE;
  }

  mach_port_t port = config_service_port();
  if (!port) {
    fprintf(stderr, "[!] Borders: could not start the border service\n");
    free(text);
    return EXIT_FAILURE;
  }

  int status = EXIT_SUCCESS;
  if (config_text_is_script(text)) {
    // A script calls borders itself, possibly several times, so the reset
    // has to be sent on its own first.
    char* reset[] = { "reset" };
    if (!config_send(port, 1, reset) || !run_config_script(path, true)) {
      status = EXIT_FAILURE;
    }
  } else {
    // Validate the lines here, so the warnings appear in the terminal, and
    // send reset plus all usable options as one update.
    struct config_line lines[CONFIG_FILE_MAX_LINES];
    int count = config_text_split(text, lines, CONFIG_FILE_MAX_LINES);
    char* arguments[CONFIG_FILE_MAX_LINES + 1];
    int argument_count = 0;
    arguments[argument_count++] = "reset";

    struct settings validation_settings = g_settings;
    for (int i = 0; i < count; ++i) {
      if (config_apply_line(&lines[i], path, &validation_settings)) {
        arguments[argument_count++] = lines[i].text;
      }
    }
    if (!config_send(port, argument_count, arguments)) status = EXIT_FAILURE;
  }

  mach_port_deallocate(mach_task_self(), port);
  free(text);
  if (status != EXIT_SUCCESS) {
    fprintf(stderr, "[!] Borders: failed to apply '%s'\n", given_path);
  }
  return status;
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
  struct config_line lines[CONFIG_FILE_MAX_LINES];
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
  free(copy);
}

// Reads the theme reference (name or absolute path) from the settings file.
// Returns false when no theme is set.
static bool config_read_theme(const char* settings_file,
                              char* reference,
                              size_t reference_size,
                              bool check_settings) {
  char* text = config_file_read(settings_file, NULL);
  if (!text) return false;
  if (check_settings) config_check_settings(settings_file, text);
  bool found = config_text_get_value(text, CONFIG_KEY_THEME, reference,
                                     reference_size);
  free(text);
  return found;
}

// Sets (or, with a NULL reference, removes) the theme in the settings file,
// keeping all other lines. The file is written next to its final name and
// renamed, so it is never half written.
static void config_write_theme(const char* settings_file,
                               const char* reference) {
  char directory[PATH_MAX];
  if (config_directory(directory, sizeof(directory))) mkdir(directory, 0755);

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
  if (!written || rename(temporary, settings_file) != 0) {
    unlink(temporary);
    printf("[!] Borders: could not update %s\n", settings_file);
  }
  free(new_text);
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

int config_command_file(const char* given_path) {
  char path[PATH_MAX];
  if (!realpath(given_path, path) || !file_exists(path)) {
    fprintf(stderr, "[!] Borders: cannot read '%s'\n", given_path);
    return EXIT_FAILURE;
  }

  int status = config_load_file(path, given_path);
  char themes_directory[PATH_MAX];
  char settings_file[PATH_MAX];
  if (status == EXIT_SUCCESS
      && config_theme_paths(themes_directory, sizeof(themes_directory),
                            settings_file, sizeof(settings_file))) {
    // A file from the themes folder is remembered by its name, so the
    // listing marks it; any other file by its absolute path.
    char real_themes_directory[PATH_MAX];
    const char* name = strrchr(path, '/') + 1;
    size_t directory_length = (size_t)(name - 1 - path);
    bool in_themes = realpath(themes_directory, real_themes_directory)
                     && strlen(real_themes_directory) == directory_length
                     && strncmp(path, real_themes_directory,
                                directory_length) == 0
                     && config_theme_reference_is_valid(name);
    config_write_theme(settings_file, in_themes ? name : path);
  }
  return status;
}

int config_command_theme(const char* name) {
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
    config_write_theme(settings_file, NULL);
    char bordersrc[PATH_MAX];
    if (find_config_file(bordersrc, sizeof(bordersrc), "borders",
                         "bordersrc")) {
      return config_load_file(bordersrc, bordersrc);
    }
    // No bordersrc: just return to the defaults.
    mach_port_t port = config_service_port();
    char* reset[] = { "reset" };
    bool sent = port && config_send(port, 1, reset);
    if (port) mach_port_deallocate(mach_task_self(), port);
    return sent ? EXIT_SUCCESS : EXIT_FAILURE;
  }

  // An absolute path works like --file.
  if (name[0] == '/') return config_command_file(name);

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

  int status = config_load_file(theme_path, name);
  if (status == EXIT_SUCCESS) {
    config_write_theme(settings_file, name);
  }
  return status;
}
