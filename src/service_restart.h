#pragma once
// A borders command and the running border service can be different
// versions after an update, e.g. when the service was started from a
// yabairc and keeps running the old program. Commands therefore send their
// version first; when it differs and the service's program file now holds
// another version, the service replaces itself with it (execv, same process,
// so launchd does not notice) and applies the command afterwards.
//
// These helpers build and read the arguments involved; they are pure, so
// they can be tested.
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// First argument of every command: "client_version=2.1.0".
#define CLIENT_VERSION_KEY "client_version="
// The restarted service is started as
//   borders --restarted [<startup options>...] --then [<command>...]
#define RESTARTED_OPT "--restarted"
#define RESTART_THEN_OPT "--then"

// Writes "client_version=<version>" into buffer.
static inline bool client_version_argument(const char* version,
                                           char* buffer,
                                           size_t size) {
  int length = snprintf(buffer, size, "%s%s", CLIENT_VERSION_KEY, version);
  return length > 0 && (size_t)length < size;
}

// When the first argument is a client version, copies the version into
// version and returns 1 (the number of arguments to skip); else returns 0.
// Commands from older versions do not send one.
static inline int client_version_take(int count,
                                      char** arguments,
                                      char* version,
                                      size_t size) {
  size_t key_length = strlen(CLIENT_VERSION_KEY);
  if (count < 1 || !arguments[0]
      || strncmp(arguments[0], CLIENT_VERSION_KEY, key_length) != 0) {
    return 0;
  }
  snprintf(version, size, "%s", arguments[0] + key_length);
  return 1;
}

// The arguments for execv of the restarted service: executable,
// --restarted, the startup options, --then and the pending command.
// Returns a NULL-terminated array (free only the array) or NULL.
static inline char** service_restart_arguments(char* executable,
                                               int startup_count,
                                               char** startup,
                                               int pending_count,
                                               char** pending) {
  int count = 3 + startup_count + pending_count;
  char** arguments = calloc((size_t)count + 1, sizeof(char*));
  if (!arguments) return NULL;
  int index = 0;
  arguments[index++] = executable;
  arguments[index++] = RESTARTED_OPT;
  for (int i = 0; i < startup_count; ++i) arguments[index++] = startup[i];
  arguments[index++] = RESTART_THEN_OPT;
  for (int i = 0; i < pending_count; ++i) arguments[index++] = pending[i];
  arguments[index] = NULL;
  return arguments;
}

// Splits the arguments of a restarted service (argv after argv[0], starting
// with --restarted) into startup options and the pending command. Returns
// false when they do not have that form.
static inline bool service_restart_split(int count,
                                         char** arguments,
                                         int* startup_count,
                                         char*** startup,
                                         int* pending_count,
                                         char*** pending) {
  if (count < 2 || strcmp(arguments[0], RESTARTED_OPT) != 0) return false;
  for (int i = 1; i < count; ++i) {
    if (strcmp(arguments[i], RESTART_THEN_OPT) == 0) {
      *startup = arguments + 1;
      *startup_count = i - 1;
      *pending = arguments + i + 1;
      *pending_count = count - i - 1;
      return true;
    }
  }
  return false;
}
