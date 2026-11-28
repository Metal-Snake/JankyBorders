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

int config_command_file(const char* given_path) {
  char path[PATH_MAX];
  if (!realpath(given_path, path) || !file_exists(path)) {
    fprintf(stderr, "[!] Borders: cannot read '%s'\n", given_path);
    return EXIT_FAILURE;
  }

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

static int config_compare_names(const void* first, const void* second) {
  return strcmp(*(char* const*)first, *(char* const*)second);
}

// Name of the theme bordersrc points to, or "" when it is not a theme link.
static void config_current_theme(const char* bordersrc,
                                 const char* themes_directory,
                                 char* name,
                                 size_t name_size) {
  name[0] = '\0';
  char target[PATH_MAX];
  ssize_t length = readlink(bordersrc, target, sizeof(target) - 1);
  if (length <= 0) return;
  target[length] = '\0';

  size_t directory_length = strlen(themes_directory);
  if (strncmp(target, themes_directory, directory_length) == 0
      && target[directory_length] == '/') {
    snprintf(name, name_size, "%s", target + directory_length + 1);
  }
}

static int config_list_themes(const char* themes_directory,
                              const char* bordersrc) {
  DIR* directory = opendir(themes_directory);
  if (!directory) {
    printf("No themes found. Put option files into %s\n", themes_directory);
    return EXIT_SUCCESS;
  }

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

  char current[PATH_MAX];
  config_current_theme(bordersrc, themes_directory, current, sizeof(current));
  printf("Themes in %s (* = current):\n", themes_directory);
  for (int i = 0; i < count; ++i) {
    printf("  %s %s\n", strcmp(names[i], current) == 0 ? "*" : " ", names[i]);
    free(names[i]);
  }
  return EXIT_SUCCESS;
}

// Points bordersrc at the theme so it is used at the next start. A regular
// bordersrc file is never overwritten.
static void config_remember_theme(const char* theme_path,
                                  const char* bordersrc) {
  struct stat info;
  if (lstat(bordersrc, &info) == 0 && !S_ISLNK(info.st_mode)) {
    printf("[!] Borders: %s is a regular file, so the theme is used now but "
           "not at the next start\n", bordersrc);
    return;
  }

  // Create the new link next to bordersrc and rename it over the old one,
  // so bordersrc is never missing.
  char temporary[PATH_MAX];
  snprintf(temporary, sizeof(temporary), "%s.%d.tmp", bordersrc, getpid());
  unlink(temporary);
  if (symlink(theme_path, temporary) != 0
      || rename(temporary, bordersrc) != 0) {
    unlink(temporary);
    printf("[!] Borders: could not update %s\n", bordersrc);
  }
}

int config_command_theme(const char* name) {
  char directory[PATH_MAX];
  char themes_directory[PATH_MAX];
  char bordersrc[PATH_MAX];
  if (!config_directory(directory, sizeof(directory))
      || snprintf(themes_directory, sizeof(themes_directory), "%s/themes",
                  directory) >= (int)sizeof(themes_directory)
      || snprintf(bordersrc, sizeof(bordersrc), "%s/bordersrc",
                  directory) >= (int)sizeof(bordersrc)) {
    fprintf(stderr, "[!] Borders: cannot determine the config directory\n");
    return EXIT_FAILURE;
  }

  if (!name) return config_list_themes(themes_directory, bordersrc);

  if (!*name || name[0] == '.' || strchr(name, '/')) {
    fprintf(stderr, "[!] Borders: invalid theme name '%s'\n", name);
    return EXIT_FAILURE;
  }
  char theme_path[PATH_MAX];
  if (snprintf(theme_path, sizeof(theme_path), "%s/%s", themes_directory,
               name) >= (int)sizeof(theme_path)
      || !file_exists(theme_path)) {
    fprintf(stderr,
            "[!] Borders: unknown theme '%s' (borders --theme lists them)\n",
            name);
    return EXIT_FAILURE;
  }

  int status = config_command_file(theme_path);
  if (status == EXIT_SUCCESS) config_remember_theme(theme_path, bordersrc);
  return status;
}
