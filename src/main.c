#include "border.h"
#include "hashtable.h"
#include "events.h"
#include "workspace_events.h"
#include "misc/extern.h"
#include "windows.h"
#include "mach.h"
#include "parse.h"
#include "misc/connection.h"
#include "misc/ax.h"
#include "misc/yabai.h"
#include "screen_capture.h"
#include "adaptive_color.h"
#include "config_commands.h"
#include "config_file.h"
#include "config_convert.h"
#include "appearance.h"
#include "mode_options.h"
#include "app_rules.h"
#include "file_watch.h"
#include "service_restart.h"
#include "version.h"
#include <stdio.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/wait.h>

extern char** environ;

#define VERSION_OPT_LONG "--version"
#define VERSION_OPT_SHRT "-v"

#define HELP_OPT_LONG "--help"
#define HELP_OPT_SHRT "-h"

#define STATUS_COMMAND "status"
// How long borders status waits for the service's answer.
#define STATUS_TIMEOUT_MS 2000

#if ADAPTIVE_COLOR_ENABLED
#define SCREEN_CAPTURE_STATUS_OPT "--screen-capture-status"
#define SCREEN_CAPTURE_REQUEST_OPT "--request-screen-capture"
#endif

// Resolved via dlsym because of availability
CFArrayRef (* JBSLSWindowIteratorGetCornerRadii)(CFTypeRef) = NULL;

pid_t g_pid;
mach_port_t g_server_port;
struct table g_windows;
struct mach_server g_mach_server;
bool g_mission_control_active = false;
// a11y=on|off from the config file, see misc/ax.h.
bool g_a11y = true;

// For replacing the service with an updated program (see service_restart.h):
// the program path as started (symlinks not resolved, so it names the
// updated program after an update), the startup options, and whether a
// theme or file replaced them since ("reset" was applied).
static char g_executable_path[PATH_MAX];
static int g_startup_option_count = 0;
static char** g_startup_options = NULL;
static bool g_startup_options_replaced = false;
struct settings g_settings = { .enabled = true,
                               .active_window = { .stype = COLOR_STYLE_SOLID,
                                                  .colors = { 0xffe1e3e4,
                                                              0xffe1e3e4,
                                                              0xffe1e3e4,
                                                              0xffe1e3e4 } },
                               .inactive_window = { .stype = COLOR_STYLE_SOLID,
                                                    .colors = { 0x00000000,
                                                                0x00000000,
                                                                0x00000000,
                                                                0x00000000 } },
                               .background = { .stype = COLOR_STYLE_SOLID,
                                               .colors = { 0x00000000,
                                                           0x00000000,
                                                           0x00000000,
                                                           0x00000000 } },
                               .border_width = 4.f,
                               .blur_radius = 0,
                               .border_style = BORDER_STYLE_ROUND,
                               .corner_fill = false,
                               .border_position = BORDER_POSITION_CENTER,
                               .hidpi = false,
                               .show_background = false,
                               .border_order = BORDER_ORDER_BELOW,
                               .active_only = false,
                               .adaptive_color = ADAPTIVE_COLOR_MODE_OFF     };

// The settings borders starts with (before any options), used by "reset".
static struct settings g_default_settings;
// The settings without the dark:/light: options; g_settings is this plus
// the options of the current mode.
static struct settings g_base_settings;
static struct mode_options g_mode_options[APPEARANCE_MODE_COUNT];
static enum appearance_mode g_appearance_mode = APPEARANCE_MODE_LIGHT;

bool g_blacklist_enabled = false;
struct table g_blacklist;
bool g_whitelist_enabled = false;
struct table g_whitelist;

static TABLE_HASH_FUNC(hash_windows) {
  return *(uint32_t *) key;
}

static TABLE_COMPARE_FUNC(cmp_windows) {
  return *(uint32_t *) key_a == *(uint32_t *) key_b;
}

static TABLE_HASH_FUNC(hash_blacklist) {
  // djb2 by Dan Bernstein
  unsigned long hash = 5381;
  char c;
  while((c = *((char*)key++))) {
    hash = ((hash << 5) + hash) + c;
  }
  return hash;
}

static TABLE_COMPARE_FUNC(cmp_blacklist) {
  return strcmp((char*)key_a, (char*)key_b) == 0;
}

// Applies the stored options of the current mode on top of settings.
static uint32_t settings_apply_mode(struct settings* settings) {
  struct mode_options* list = &g_mode_options[g_appearance_mode];
  bool quiet = g_parse_quiet;
  g_parse_quiet = true;  // they were checked when they were stored
  uint32_t mask = parse_settings(settings, list->count, list->options);
  g_parse_quiet = quiet;
  return mask;
}

// Applies options for all windows. "reset" (the last one counts) starts
// from the defaults and forgets filters, per-window settings and the
// dark:/light: options; dark:/light: options are stored for their mode (one
// value per key); all others change the base settings and replace stored
// mode values with the same key. result is the base settings plus the
// options of the current mode. The returned mask covers only this message.
static uint32_t settings_apply_global(int count,
                                      char** arguments,
                                      bool* was_reset,
                                      struct settings* result) {
  int first_option = 0;
  for (int i = 0; i < count; ++i) {
    if (strcmp(arguments[i], "reset") == 0) first_option = i + 1;
  }
  bool reset = first_option > 0;

  struct settings base = reset ? g_default_settings : g_base_settings;
  if (reset) {
    for (int mode = 0; mode < APPEARANCE_MODE_COUNT; ++mode) {
      mode_options_clear(&g_mode_options[mode]);
    }
    app_rules_clear();
    // Per-window settings (apply-to) belong to the previous appearance.
    for (int i = 0; i < g_windows.capacity; ++i) {
      for (struct bucket* bucket = g_windows.buckets[i];
           bucket;
           bucket = bucket->next) {
        struct border* border = bucket->value;
        if (border) border->setting_override.enabled = false;
      }
    }
  }

  // The update mask only describes what this message changes; the stored
  // mode options are re-applied below without adding to it.
  uint32_t mask = 0;
  bool quiet = g_parse_quiet;
  for (int i = first_option; i < count; ++i) {
    enum appearance_mode mode;
    const char* option = NULL;
    char app[APP_NAME_MAX];
    const char* app_option = NULL;
    if (app_option_split(arguments[i], app, sizeof(app), &app_option)) {
      // Store a valid rule for the application; the windows get it below.
      struct settings check = base;
      g_parse_quiet = true;
      bool valid = parse_settings(&check, 1, &arguments[i]) != 0;
      g_parse_quiet = quiet;
      if (valid && app_rules_add(app, app_option)) {
        mask |= BORDER_UPDATE_MASK_ALL;
      }
    } else if (mode_option_split(arguments[i], &mode, &option)) {
      // Store a valid mode option (one value per key); it takes effect
      // below when its mode is active, otherwise on the next switch.
      struct settings check = base;
      g_parse_quiet = true;
      bool valid = parse_settings(&check, 1, &arguments[i]) != 0;
      if (valid && mode == g_appearance_mode) {
        char* mode_option = (char*)option;
        struct settings apply_check = base;
        mask |= parse_settings(&apply_check, 1, &mode_option);
      }
      g_parse_quiet = quiet;
      if (valid) mode_options_add(&g_mode_options[mode], option);
    } else if (mode_option_is_allowed(arguments[i])) {
      // An option given without a mode wins over values stored for the
      // modes, otherwise "borders active_color=..." would have no effect
      // while the theme sets active_color for the current mode.
      for (int other = 0; other < APPEARANCE_MODE_COUNT; ++other) {
        mode_options_remove_key(&g_mode_options[other], arguments[i]);
      }
    }
  }

  mask |= parse_settings(&base, count - first_option,
                         arguments + first_option);
  g_base_settings = base;
  *result = base;
  settings_apply_mode(result);
  if (was_reset) *was_reset = reset;
  return mask;
}

// Applies the options of the current macOS appearance after a switch
// between dark and light mode.
static void appearance_apply_current(void) {
  enum appearance_mode mode = appearance_is_dark() ? APPEARANCE_MODE_DARK
                                                   : APPEARANCE_MODE_LIGHT;
  if (mode == g_appearance_mode) return;
  debug("Appearance changed: %s mode\n",
        mode == APPEARANCE_MODE_DARK ? "dark" : "light");
  g_appearance_mode = mode;
  if (!g_mode_options[APPEARANCE_MODE_DARK].count
      && !g_mode_options[APPEARANCE_MODE_LIGHT].count) {
    return;
  }

  struct settings settings = g_base_settings;
  settings_apply_mode(&settings);
  bool recreate = (settings.border_style == BORDER_STYLE_NONE)
                  != (g_settings.border_style == BORDER_STYLE_NONE);
  g_settings = settings;
  windows_refresh_app_rules(&g_windows);
  if (recreate) {
    windows_recreate_all_borders(&g_windows);
    events_schedule_space_refresh();
  } else {
    windows_update_all(&g_windows);
  }
}

static void appearance_changed(void) {
  appearance_apply_current();
  // The preference can lag behind the notification; look again shortly.
  DELAY_ASYNC_EXEC_ON_MAIN_THREAD(300000, appearance_apply_current();)
}

static void apply_arguments(int argument_count, char** arguments);

// The version that borders --version of path prints, e.g. "borders-v2.1.0".
static bool executable_version(const char* path, char* version, size_t size) {
  int output[2];
  if (pipe(output) != 0) return false;
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, output[1], STDOUT_FILENO);
  posix_spawn_file_actions_addclose(&actions, output[0]);
  char* arguments[] = { (char*)path, VERSION_OPT_LONG, NULL };
  pid_t pid = 0;
  int result = posix_spawn(&pid, path, &actions, NULL, arguments, environ);
  posix_spawn_file_actions_destroy(&actions);
  close(output[1]);
  if (result != 0) {
    close(output[0]);
    return false;
  }

  ssize_t length = read(output[0], version, size - 1);
  close(output[0]);
  int status = 0;
  waitpid(pid, &status, 0);
  if (length <= 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    return false;
  }
  version[length] = '\0';
  version[strcspn(version, "\r\n")] = '\0';
  return true;
}

// A command of another version arrived. When the program file of this
// service now holds another version (it was updated while running), the
// service replaces itself with it and passes the command on; the new
// program starts with the theme, or the startup options when no theme was
// loaded since, and then applies the command. Returns only when nothing was
// replaced.
static void service_restart_if_updated(const char* client_version,
                                       int pending_count,
                                       char** pending) {
  char file_version[64];
  if (!g_executable_path[0]
      || !executable_version(g_executable_path, file_version,
                             sizeof(file_version))) {
    return;
  }
  if (strcmp(file_version, BORDERS_VERSION_OUTPUT) == 0) {
    printf("[?] Borders: a borders %s command was sent to this service "
           "(version %s); its program file is unchanged\n", client_version,
           BORDERS_VERSION);
    return;
  }

  bool replay_startup = !g_startup_options_replaced;
  char** arguments = service_restart_arguments(
      g_executable_path,
      replay_startup ? g_startup_option_count : 0,
      g_startup_options,
      pending_count,
      pending);
  if (!arguments) return;
  printf("[!] Borders: %s was updated to %s, restarting it\n",
         BORDERS_VERSION_OUTPUT, file_version);
  fflush(stdout);
  fflush(stderr);
  execv(g_executable_path, arguments);
  printf("[!] Borders: could not restart %s: %s\n", g_executable_path,
         strerror(errno));
  free(arguments);
}

static void service_status_text(char* text, size_t text_size);

static void message_handler(void* data, uint32_t len,
                            char* reply, size_t reply_size) {
  char** arguments = NULL;
  int argument_count = 0;
  if (!mach_decode_arguments(data, len, &arguments, &argument_count)) return;
  // borders status is a request: it carries a reply port and only asks.
  if (reply && argument_count == 1
      && strcmp(arguments[0], STATUS_COMMAND) == 0) {
    service_status_text(reply, reply_size);
    free(arguments);
    return;
  }
  char client_version[32] = "";
  int skip = client_version_take(argument_count, arguments, client_version,
                                 sizeof(client_version));
  if (skip && strcmp(client_version, BORDERS_VERSION) != 0) {
    service_restart_if_updated(client_version, argument_count - skip,
                               arguments + skip);
  }
  if (argument_count > skip) {
    apply_arguments(argument_count - skip, arguments + skip);
  }
  free(arguments);
}

// Applies options to the running service, as sent by a borders command or
// by a reload of the active theme file.
static void apply_arguments(int argument_count, char** arguments) {
  if (!parse_settings_scope_is_valid(argument_count, arguments)) {
    printf("[?] Borders: process-wide settings cannot be applied to one window\n");
    return;
  }

  uint32_t update_mask = 0;
  enum adaptive_color_mode previous_adaptive_mode = g_settings.adaptive_color;

  // Settings for one window (apply-to) work on the current settings and
  // leave the base and mode options alone.
  if (parse_settings_apply_target(argument_count, arguments) > 0) {
    struct settings settings = g_settings;
    parse_settings(&settings, argument_count, arguments);
    struct border* border = table_find(&g_windows, &settings.apply_to);
    if (border) {
      border->setting_override = settings;
      border->setting_override.enabled = true;
      border->needs_redraw = true;
      border_update(border, true);
    }
    return;
  }

  bool reset = false;
  struct settings settings;
  update_mask = settings_apply_global(argument_count, arguments, &reset,
                                      &settings);
  // A theme or file replaced the startup options; a restart after an
  // update loads the remembered theme instead of them.
  if (reset) g_startup_options_replaced = true;

  if (reset) {
    // Recreating the helper windows makes every border flicker, so only do
    // it when a setting that needs new windows actually changes.
    bool recreate = settings.hidpi != g_settings.hidpi
                    || settings.active_only != g_settings.active_only
                    || (settings.border_style == BORDER_STYLE_NONE)
                       != (g_settings.border_style == BORDER_STYLE_NONE);
    update_mask &= ~BORDER_UPDATE_MASK_RECREATE_ALL;
    update_mask |= recreate ? BORDER_UPDATE_MASK_RECREATE_ALL
                            : BORDER_UPDATE_MASK_ALL;
    update_mask |= BORDER_UPDATE_MASK_ADAPTIVE;
  }

  {
    g_settings = settings;
    // The rules per application build on the settings for all windows.
    windows_refresh_app_rules(&g_windows);
    for (int i = 0; i < g_windows.capacity; ++i) {
      struct bucket* bucket = g_windows.buckets[i];
      while (bucket) {
        if (bucket->value) {
          struct border* border = bucket->value;
          if (border->setting_override.enabled) {
            uint32_t window_update_mask
              = parse_settings_override(&border->setting_override,
                                        argument_count,
                                        arguments                   );

            if (window_update_mask
                && !((update_mask & BORDER_UPDATE_MASK_ALL)
                     || (update_mask & BORDER_UPDATE_MASK_RECREATE_ALL))) {
              border->needs_redraw = true;
              border_update(border, true);
            }
          }
        }
        bucket = bucket->next;
      }
    }
  }


  if (update_mask & BORDER_UPDATE_MASK_ADAPTIVE) {
    windows_adaptive_mode_changed(&g_windows,
                                  previous_adaptive_mode,
                                  g_settings.adaptive_color);
  }

  if (update_mask & BORDER_UPDATE_MASK_RECREATE_ALL) {
    windows_recreate_all_borders(&g_windows);
    // Helper creation and Space assignment are asynchronous. Reuse the
    // bounded consistency series so runtime hidpi/active-only/filter changes
    // cannot leave the recreated focused helper waiting for another event.
    events_schedule_space_refresh();
  } else if (update_mask & BORDER_UPDATE_MASK_ALL) {
    windows_update_all(&g_windows);
  } else if (update_mask & BORDER_UPDATE_MASK_ACTIVE) {
    windows_update_active(&g_windows);
  } else if (update_mask & BORDER_UPDATE_MASK_INACTIVE) {
    windows_update_inactive(&g_windows);
  }

  // borders flash[=<color>]: let the focused border blink, after the other
  // options of the same call.
  for (int i = 0; i < argument_count; ++i) {
    if (strcmp(arguments[i], "flash") == 0) {
      windows_flash_focused(&g_windows, NULL);
    } else if (strncmp(arguments[i], "flash=", 6) == 0) {
      // A colour only for this flash
      struct color_style color;
      bool quiet = g_parse_quiet;
      g_parse_quiet = true;
      bool valid = parse_color_value(arguments[i] + 6, &color);
      g_parse_quiet = quiet;
      if (valid) windows_flash_focused(&g_windows, &color);
    }
  }
}

// Live reload of the active theme: the service watches the config file (to
// notice a different theme) and the active theme file, and applies the
// theme again when its file is saved.
static struct file_watch* g_config_watch = NULL;
static struct file_watch* g_theme_watch = NULL;
static char g_watched_theme[PATH_MAX];

static void theme_file_changed(void* context) {
  (void)context;
  char* text = config_file_read(g_watched_theme, NULL);
  if (!text) {
    printf("[!] Borders: cannot reload %s\n", g_watched_theme);
    return;
  }
  const char* name = strrchr(g_watched_theme, '/');
  name = name ? name + 1 : g_watched_theme;
  if (config_text_is_script(text)) {
    char error[256];
    char* converted = config_convert_script(text, name, error, sizeof(error));
    free(text);
    if (!converted) {
      printf("[!] Borders: cannot reload %s (%s)\n", g_watched_theme, error);
      return;
    }
    text = converted;
  }

  char** options = NULL;
  int option_count = config_collect_options(g_watched_theme, text, &options);
  free(text);
  char** arguments = calloc((size_t)option_count + 1, sizeof(char*));
  if (arguments) {
    arguments[0] = "reset";
    for (int i = 0; i < option_count; ++i) arguments[i + 1] = options[i];
    // Warnings were printed while collecting; do not repeat them.
    g_parse_quiet = true;
    apply_arguments(option_count + 1, arguments);
    g_parse_quiet = false;
    printf("[i] Borders: reloaded %s\n", g_watched_theme);
  }
  free(arguments);
  config_free_options(options, option_count);
}

// Watches the file the appearance currently comes from, if it changed.
static void theme_watch_update(void) {
  char path[PATH_MAX];
  if (!config_active_file(path, sizeof(path))) path[0] = '\0';
  if (strcmp(path, g_watched_theme) == 0) return;

  file_watch_stop(g_theme_watch);
  g_theme_watch = NULL;
  snprintf(g_watched_theme, sizeof(g_watched_theme), "%s", path);
  if (path[0]) {
    g_theme_watch = file_watch_start(path, theme_file_changed, NULL);
  }
}

// a11y from the config file. macOS ties the accessibility permission to
// this exact program file, so every update loses it; while it is missing,
// the service asks for it once per program file: macOS shows its dialog,
// which leads to System Settings, but does not tell whether the user
// agreed, so asking at every start would repeat it after "Don't Allow".
// The path is resolved: Homebrew's opt symlink stays the same across
// updates, the Cellar folder it points to does not. Once granted, the
// permission is used at once, without a restart (ax_get_front_window
// checks it each time and logs when it is missing or granted). a11y=off or
// a11y_prompt=off never ask. Only a start asks: when the config file
// changes while borders runs, macOS accepts the request but shows no
// dialog (tested on macOS 27).
static void a11y_load(bool at_start) {
  g_a11y = config_a11y_enabled();
  char program[PATH_MAX];
  if (at_start && g_a11y && !ax_check_trust(true)
      && g_executable_path[0] && realpath(g_executable_path, program)
      && config_a11y_prompt_due(program)) {
    ax_check_trust(false);
    config_a11y_prompt_remember(program);
  }
}

// blacklist and whitelist from the config file. At start-up they are set
// before the first borders exist; later, a changed list recreates the
// borders, since it decides which windows get one at all.
static void filters_load(bool at_start) {
  static char loaded[2][CONFIG_FILTER_MAX];
  bool changed = false;
  for (int index = 0; index < 2; ++index) {
    bool blacklist = index == 0;
    char value[CONFIG_FILTER_MAX];
    config_read_filter(blacklist, value, sizeof(value));
    if (strcmp(value, loaded[index]) == 0) continue;
    if (parse_filter_list(blacklist, value)) {
      snprintf(loaded[index], sizeof(loaded[index]), "%s", value);
      changed = true;
    } else {
      printf("[!] Borders: failed to update the %s\n",
             blacklist ? "blacklist" : "whitelist");
    }
  }
  if (changed && !at_start) {
    windows_recreate_all_borders(&g_windows);
    events_schedule_space_refresh();
  }
}

// Colour, count and length of borders flash from the config file.
static void flash_settings_load(void) {
  struct flash_settings flash;
  config_read_flash_settings(&flash);
  windows_set_flash_settings(&flash);
}

static void config_file_changed(void* context) {
  (void)context;
  a11y_load(false);
  filters_load(false);
  flash_settings_load();
  theme_watch_update();
}

static void reload_watch_start(void) {
  flash_settings_load();
  char settings_file[PATH_MAX];
  if (config_settings_file(settings_file, sizeof(settings_file))) {
    g_config_watch = file_watch_start(settings_file, config_file_changed,
                                      NULL);
  }
  theme_watch_update();
}

#if ADAPTIVE_COLOR_ENABLED
// macOS checks and grants the screen capture permission for the
// "responsible" application of a process. For a command typed in a terminal
// that is the terminal application, not the borders program, so these
// commands cannot tell whether the borders service has the permission. The
// output says so; the service logs a missing permission itself.
#define SCREEN_CAPTURE_SUBJECT_NOTE \
  "(macOS checks the application this command runs in, e.g. the terminal)"
#define SCREEN_CAPTURE_SERVICE_NOTE \
  "The borders service has a permission of its own: switch it on for " \
  "borders in System Settings > Privacy & Security > Screen & System Audio " \
  "Recording. When adaptive_color is on and it is missing, the service " \
  "writes \"screen capture permission is not granted\" to its error log; " \
  "borders status shows whether it has the permission.\n"

static int screen_capture_command(const char* option) {
  enum screen_capture_permission_status status =
      screen_capture_permission_status();
  if (strcmp(option, SCREEN_CAPTURE_STATUS_OPT) == 0) {
    const char* value = status == SCREEN_CAPTURE_PERMISSION_GRANTED
                        ? "granted"
                        : status == SCREEN_CAPTURE_PERMISSION_DENIED
                          ? "not granted"
                          : "unsupported";
    fprintf(stdout,
            "Screen capture permission of this command: %s\n"
            SCREEN_CAPTURE_SUBJECT_NOTE "\n"
            SCREEN_CAPTURE_SERVICE_NOTE,
            value);
    return EXIT_SUCCESS;
  }

  if (status == SCREEN_CAPTURE_PERMISSION_UNSUPPORTED) {
    fprintf(stderr, "[!] Borders: Screen capture is unsupported on this macOS version\n");
    return EXIT_FAILURE;
  }
  if (status != SCREEN_CAPTURE_PERMISSION_GRANTED) {
    (void)screen_capture_permission_request();
    status = screen_capture_permission_status();
  }
  if (status == SCREEN_CAPTURE_PERMISSION_GRANTED) {
    fprintf(stdout,
            "Screen capture permission of this command: granted\n"
            SCREEN_CAPTURE_SUBJECT_NOTE "\n"
            SCREEN_CAPTURE_SERVICE_NOTE);
  } else {
    fprintf(stdout,
            "Screen capture permission of this command: not granted yet\n"
            SCREEN_CAPTURE_SUBJECT_NOTE "\n"
            "Switch it on in System Settings > Privacy & Security > Screen & "
            "System Audio Recording, then restart borders when it runs from "
            "there.\n"
            SCREEN_CAPTURE_SERVICE_NOTE);
  }
  return EXIT_SUCCESS;
}
#endif

// The answer of the running service to borders status: its own view of the
// permissions, which macOS grants per program file. A command typed in a
// terminal would only see the terminal's permissions.
static void service_status_text(char* text, size_t text_size) {
  char program[PATH_MAX];
  const char* program_file = g_executable_path[0]
                             && realpath(g_executable_path, program)
                             ? program
                             : g_executable_path;
  const char* accessibility = !g_a11y
      ? "not used (a11y=off in the config file)"
      : AXIsProcessTrusted()
        ? "granted"
        : "not granted\n"
          "  Switch borders on in System Settings > Privacy & Security >\n"
          "  System & App Protection Override (Accessibility before macOS\n"
          "  27). If it is not listed, add it with + > Recently Requested.\n"
          "  If it is not there either, remove the a11y_asked line from\n"
          "  ~/.config/borders/config and restart borders, so it asks again";
  int written = snprintf(text, text_size,
                         "%s running as process %d\n"
                         "Program file: %s\n"
                         "Accessibility permission: %s\n",
                         BORDERS_VERSION_OUTPUT, (int)getpid(),
                         program_file[0] ? program_file : "unknown",
                         accessibility);
#if ADAPTIVE_COLOR_ENABLED
  if (written > 0 && (size_t)written < text_size) {
    snprintf(text + written, text_size - (size_t)written,
             "Screen capture permission: %s\n",
             screen_capture_permission_allowed() ? "granted" : "not granted");
  }
#else
  (void)written;
#endif
}

// borders status: asks the running service and prints its answer.
static int status_command(void) {
  mach_port_t port = mach_get_bs_port(BS_NAME);
  if (!port) {
    fprintf(stderr, "borders is not running\n");
    return EXIT_FAILURE;
  }

  char* request[] = { STATUS_COMMAND };
  void* message = NULL;
  uint32_t length = 0;
  char reply[MACH_REPLY_MAX];
  bool answered = mach_encode_arguments(1, request, &message, &length)
                  && mach_send_request(port, message, length, reply,
                                       sizeof(reply), STATUS_TIMEOUT_MS)
                  && reply[0];
  free(message);
  mach_port_deallocate(mach_task_self(), port);
  if (!answered) {
    fprintf(stderr, "The running borders service did not answer; it is "
                    "older than %s or busy\n", BORDERS_VERSION);
    return EXIT_FAILURE;
  }
  fputs(reply, stdout);
  return EXIT_SUCCESS;
}

static bool send_args_to_server(mach_port_t port, int argc, char** argv) {
  return config_send_command(port, argc - 1, argv + 1);
}

static void event_callback(CFMachPortRef port, void* message, CFIndex size, void* context) {
  (void)port;
  (void)message;
  (void)size;
  (void)context;
  int cid = SLSMainConnectionID();
  CGEventRef event = SLEventCreateNextEvent(cid);
  if (!event) return;
  do {
    CFRelease(event);
    event = SLEventCreateNextEvent(cid);
  } while (event);
}

void load_symbols() {
  if (__builtin_available(macOS 26.0, *)) {
    void* lib = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY | RTLD_LOCAL);
    if (lib) {
      JBSLSWindowIteratorGetCornerRadii = dlsym(lib, "SLSWindowIteratorGetCornerRadii");
    }
  }
}

int main(int argc, char** argv) {
  // borders keeps running, so fully buffered output (a pipe or log file)
  // would never show warnings such as "Invalid argument". Write every line
  // as soon as it is complete.
  setvbuf(stdout, NULL, _IOLBF, 0);
  // A closed output pipe (e.g. "borders | grep ...") must not end the
  // service when it prints a warning.
  signal(SIGPIPE, SIG_IGN);

  if (argc > 1 && ((strcmp(argv[1], VERSION_OPT_LONG) == 0)
                   || (strcmp(argv[1], VERSION_OPT_SHRT) == 0))) {
    fprintf(stdout, "%s\n", BORDERS_VERSION_OUTPUT);
    exit(EXIT_SUCCESS);
  }

  // A service that replaced itself with an updated program (see
  // service_restart.h): start as before with the startup options, then
  // apply the command that triggered the restart.
  bool restarted = false;
  int pending_count = 0;
  char** pending = NULL;
  char** restart_argv = NULL;
  if (argc > 1 && strcmp(argv[1], RESTARTED_OPT) == 0) {
    int startup_count = 0;
    char** startup = NULL;
    if (!service_restart_split(argc - 1, argv + 1, &startup_count, &startup,
                               &pending_count, &pending)) {
      fprintf(stderr, "[!] Borders: invalid restart arguments\n");
      return EXIT_FAILURE;
    }
    restart_argv = calloc((size_t)startup_count + 2, sizeof(char*));
    if (!restart_argv) return EXIT_FAILURE;
    restart_argv[0] = argv[0];
    for (int i = 0; i < startup_count; ++i) restart_argv[i + 1] = startup[i];
    argc = startup_count + 1;
    argv = restart_argv;
    restarted = true;
  }

  if (argc > 1 && ((strcmp(argv[1], HELP_OPT_LONG) == 0)
                   || (strcmp(argv[1], HELP_OPT_SHRT) == 0))) {
    fprintf(stdout, "Refer to the man page for help: man borders\n");
    exit(EXIT_SUCCESS);
  }

  // borders status only asks the running service; it never starts one.
  if (argc == 2 && strcmp(argv[1], STATUS_COMMAND) == 0) {
    return status_command();
  }

#if ADAPTIVE_COLOR_ENABLED
  // Permission utilities must remain usable without starting an instance or
  // prompting for Accessibility access. A normal start never passes either
  // option, so login cannot trigger the screen-capture prompt.
  if (argc == 2
      && (strcmp(argv[1], SCREEN_CAPTURE_STATUS_OPT) == 0
          || strcmp(argv[1], SCREEN_CAPTURE_REQUEST_OPT) == 0)) {
    return screen_capture_command(argv[1]);
  }
#endif

  if (!parse_settings_scope_is_valid(argc - 1, argv + 1)) {
    fprintf(stderr,
            "[?] Borders: process-wide settings cannot be applied to one window\n");
    return EXIT_FAILURE;
  }

  if (!table_init(&g_blacklist, 64, hash_blacklist, cmp_blacklist)
      || !table_init(&g_whitelist, 64, hash_blacklist, cmp_blacklist)) {
    error("[!] Borders: Failed to allocate application filters\n");
  }
  g_default_settings = g_settings;

  // borders --file <path> and borders theme [<name>] load a configuration
  // file into the running service (starting it if necessary) and exit.
  // Both accept one of --keep/--copy/--move before or after the file.
  if (argc >= 2 && (strcmp(argv[1], FILE_OPT) == 0
                    || strcmp(argv[1], FILE_SHORT_OPT) == 0
                    || strcmp(argv[1], THEME_OPT) == 0
                    || strcmp(argv[1], THEME_ALIAS_OPT) == 0)) {
    bool is_file = strcmp(argv[1], FILE_OPT) == 0
                   || strcmp(argv[1], FILE_SHORT_OPT) == 0;
    const char* target = NULL;
    int import_override = -1;
    int preview_mode = -1;
    bool usage_error = argc > 4;
    for (int i = 2; i < argc && !usage_error; ++i) {
      enum config_file_import mode;
      if (config_file_import_option(argv[i], &mode)) {
        usage_error = import_override >= 0;
        import_override = (int)mode;
      } else if (!is_file && (strcmp(argv[i], NO_PREVIEW_OPT) == 0
                              || strcmp(argv[i], PREVIEW_OPT) == 0)) {
        usage_error = preview_mode >= 0;
        preview_mode = strcmp(argv[i], PREVIEW_OPT) == 0 ? 1 : 0;
      } else if (!target) {
        target = argv[i];
      } else {
        usage_error = true;
      }
    }
    if (usage_error || (is_file && !target)) {
      fprintf(stderr, "Usage: borders -f|--file <path> [--keep|--copy|--move]\n"
                      "       borders theme [<name>|<path> [--keep|--copy|"
                      "--move]|--clear]\n"
                      "       borders theme [--preview|--no-preview]\n");
      return EXIT_FAILURE;
    }
    return is_file ? config_command_file(target, import_override)
                   : config_command_theme(target, import_override,
                                          preview_mode);
  }

  // Started by --file/theme: default settings, no bordersrc.
  bool background_server = argc == 2
                           && strcmp(argv[1], BACKGROUND_SERVER_OPT) == 0;
  int option_count = background_server ? 0 : argc - 1;

  // Check the options on a copy (this prints the warnings); a running
  // instance gets them sent, otherwise this process applies them below.
  struct settings validation_settings = g_settings;
  uint32_t update_mask = parse_settings(&validation_settings, option_count,
                                        argv + 1);
  // A restarted service is the instance itself; its old command port may
  // still be registered for a moment.
  mach_port_t server_port = restarted ? MACH_PORT_NULL
                                      : mach_get_bs_port(BS_NAME);
  if (server_port && background_server) {
    mach_port_deallocate(mach_task_self(), server_port);
    return EXIT_SUCCESS;
  }
  if (server_port) {
    bool sent = update_mask && send_args_to_server(server_port, argc, argv);
    mach_port_deallocate(mach_task_self(), server_port);
    if (update_mask) return sent ? EXIT_SUCCESS : EXIT_FAILURE;
    error("A borders instance is already running and no valid arguments"
          " were provided. To modify properties of the running instance"
          " provide them as arguments.\n");
  }

  // This process is the border service from here on. Remember how it was
  // started, so it can replace itself after an update.
  uint32_t executable_size = sizeof(g_executable_path);
  if (_NSGetExecutablePath(g_executable_path, &executable_size) == 0
      && g_executable_path[0] != '/') {
    // Made absolute without resolving symlinks: after an update, a symlink
    // such as Homebrew's opt/jankyborders/bin/borders names the new program.
    char relative[PATH_MAX];
    char directory[PATH_MAX];
    snprintf(relative, sizeof(relative), "%s", g_executable_path);
    if (!getcwd(directory, sizeof(directory))
        || snprintf(g_executable_path, sizeof(g_executable_path), "%s/%s",
                    directory, relative) >= (int)sizeof(g_executable_path)) {
      g_executable_path[0] = '\0';
    }
  } else if (executable_size > sizeof(g_executable_path)) {
    g_executable_path[0] = '\0';
  }
  g_startup_option_count = option_count;
  g_startup_options = argv + 1;
  g_appearance_mode = appearance_is_dark() ? APPEARANCE_MODE_DARK
                                           : APPEARANCE_MODE_LIGHT;
  g_base_settings = g_settings;
  g_parse_quiet = true;
  settings_apply_global(option_count, argv + 1, NULL, &g_settings);
  g_parse_quiet = false;

  // Without options, the appearance comes from the theme set in
  // <config>/borders/config (borders theme/--file) or else from the
  // deprecated bordersrc. It is read here, before the first borders are
  // drawn. Scripts in the old format are converted in memory, never run;
  // at start-up nobody watches, so the file itself is left unchanged.
  char config_path[PATH_MAX];
  bool use_config = false;
  if (!update_mask && !background_server) {
    use_config = config_remembered_file(config_path, sizeof(config_path));
    if (!use_config
        && find_config_file(config_path, sizeof(config_path),
                            "borders", "bordersrc")) {
      printf("[!] Borders: bordersrc is deprecated, move it into the themes "
             "folder and run borders theme <name> (see man borders)\n");
      use_config = true;
    }
  }
  if (use_config) {
    // Name the real file in warnings.
    char resolved_path[PATH_MAX];
    const char* location = realpath(config_path, resolved_path)
                           ? resolved_path
                           : config_path;
    const char* name = strrchr(location, '/');
    name = name ? name + 1 : location;

    char* config_text = config_file_read(config_path, NULL);
    if (config_text && config_text_is_script(config_text)) {
      char error[256];
      char* converted = config_convert_script(config_text, name, error,
                                              sizeof(error));
      free(config_text);
      config_text = converted;
      if (converted) {
        printf("[!] Borders: %s is a script in the old format; it was "
               "converted for this start only. Run borders --file %s to "
               "convert the file.\n", location, location);
      } else {
        printf("[!] Borders: %s is a script in the old format that cannot "
               "be converted (%s); starting with the defaults\n", location,
               error);
      }
    } else if (!config_text) {
      printf("[!] Borders: cannot use %s, starting with the defaults\n",
             location);
    }
    if (config_text) {
      char** options = NULL;
      int option_count = config_collect_options(location, config_text,
                                                &options);
      g_parse_quiet = true;
      settings_apply_global(option_count, options, NULL, &g_settings);
      g_parse_quiet = false;
      config_free_options(options, option_count);
      free(config_text);
    }
  }

  a11y_load(true);
  filters_load(true);

  load_symbols();
  pid_for_task(mach_task_self(), &g_pid);
  if (!table_init(&g_windows, 1024, hash_windows, cmp_windows)) {
    error("[!] Borders: Failed to allocate window table\n");
  }

  g_server_port = create_connection_server_port();

  int cid = SLSMainConnectionID();
  events_register(cid);
  workspace_events_register();

  mach_port_t port;
  CGError err = SLSGetEventPort(cid, &port);
  if (err == kCGErrorSuccess) {
    CFMachPortRef cf_mach_port = CFMachPortCreateWithPort(NULL,
                                                          port,
                                                          event_callback,
                                                          NULL,
                                                          false          );
    if (cf_mach_port) {
      _CFMachPortSetOptions(cf_mach_port, 0x40);
      CFRunLoopSourceRef source = CFMachPortCreateRunLoopSource(NULL,
                                                                cf_mach_port,
                                                                0            );
      if (source) {
        CFRunLoopAddSource(CFRunLoopGetCurrent(),
                           source,
                           kCFRunLoopDefaultMode);
        CFRelease(source);
      }
      CFRelease(cf_mach_port);
    }
  }

  windows_add_existing_windows(&g_windows);
  events_schedule_space_refresh();

  // After a restart the old registration of the command port may take a
  // moment to disappear.
  bool server_started = mach_server_begin(&g_mach_server, message_handler);
  for (int attempt = 0; restarted && !server_started && attempt < 40;
       ++attempt) {
    usleep(50000);
    server_started = mach_server_begin(&g_mach_server, message_handler);
  }
  if (!server_started) {
    error("[!] Borders: Failed to start command server\n");
  }
  if (restarted) {
    printf("[!] Borders: running %s\n", BORDERS_VERSION_OUTPUT);
    if (pending_count > 0) apply_arguments(pending_count, pending);
  }
  appearance_observe(appearance_changed);
  reload_watch_start();

  #ifdef _YABAI_INTEGRATION
  yabai_register_mach_port(&g_windows);
  #endif
  CFRunLoopRun();
  return 0;
}
