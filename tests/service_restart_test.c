#include <assert.h>
#include <stdio.h>
#include "../src/service_restart.h"
#include "../src/version.h"

static void test_version_argument_round_trip(void) {
  char argument[64];
  assert(client_version_argument(BORDERS_VERSION, argument, sizeof(argument)));
  assert(strcmp(argument, "client_version=" BORDERS_VERSION) == 0);

  char* arguments[] = { argument, "theme" };
  char version[32] = "";
  assert(client_version_take(2, arguments, version, sizeof(version)) == 1);
  assert(strcmp(version, BORDERS_VERSION) == 0);

  // Commands of older versions send no version.
  char* old[] = { "active_color=0xffffffff" };
  version[0] = '\0';
  assert(client_version_take(1, old, version, sizeof(version)) == 0);
  assert(version[0] == '\0');
  assert(client_version_take(0, old, version, sizeof(version)) == 0);

  // Too small a buffer is reported.
  char tiny[8];
  assert(!client_version_argument(BORDERS_VERSION, tiny, sizeof(tiny)));
}

static void test_restart_arguments_round_trip(void) {
  char* startup[] = { "active_color=0xff00ff00", "width=6" };
  char* pending[] = { "reset", "style=round" };
  char** arguments = service_restart_arguments("/opt/bin/borders", 2, startup,
                                               2, pending);
  assert(arguments);
  assert(strcmp(arguments[0], "/opt/bin/borders") == 0);
  assert(strcmp(arguments[1], RESTARTED_OPT) == 0);
  assert(strcmp(arguments[4], RESTART_THEN_OPT) == 0);
  assert(arguments[7] == NULL);

  int startup_count = -1, pending_count = -1;
  char** split_startup = NULL;
  char** split_pending = NULL;
  assert(service_restart_split(6, arguments + 1, &startup_count,
                               &split_startup, &pending_count,
                               &split_pending));
  assert(startup_count == 2 && pending_count == 2);
  assert(strcmp(split_startup[1], "width=6") == 0);
  assert(strcmp(split_pending[0], "reset") == 0);
  free(arguments);

  // Without startup options and command.
  arguments = service_restart_arguments("borders", 0, NULL, 0, NULL);
  assert(service_restart_split(2, arguments + 1, &startup_count,
                               &split_startup, &pending_count,
                               &split_pending));
  assert(startup_count == 0 && pending_count == 0);
  free(arguments);

  // Not a restart.
  char* plain[] = { "--background-server" };
  assert(!service_restart_split(1, plain, &startup_count, &split_startup,
                                &pending_count, &split_pending));
  char* missing_then[] = { RESTARTED_OPT, "width=6" };
  assert(!service_restart_split(2, missing_then, &startup_count,
                                &split_startup, &pending_count,
                                &split_pending));
}

int main(void) {
  test_version_argument_round_trip();
  test_restart_arguments_round_trip();
  puts("service_restart_test: ok");
  return 0;
}
