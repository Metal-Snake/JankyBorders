// Tests src/file_watch.c: a write, a replacement (as editors save), a write
// after the replacement, several quick writes counting once, a file that
// is created later, and stopping.
#include <CoreFoundation/CoreFoundation.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "../src/file_watch.h"

static int changes = 0;

static void changed(void* context) {
  (void)context;
  changes++;
}

// Lets the main queue run (the watch delivers its callbacks there).
static void run_for(double seconds) {
  CFRunLoopRunInMode(kCFRunLoopDefaultMode, seconds, false);
}

static void write_text(const char* path, const char* mode, const char* text) {
  FILE* file = fopen(path, mode);
  assert(file);
  assert(fputs(text, file) >= 0);
  assert(fclose(file) == 0);
}

int main(void) {
  char directory[] = "/tmp/file_watch_test.XXXXXX";
  assert(mkdtemp(directory));
  char path[256];
  char replacement[256];
  snprintf(path, sizeof(path), "%s/theme", directory);
  snprintf(replacement, sizeof(replacement), "%s/theme.new", directory);
  write_text(path, "w", "width=3\n");

  struct file_watch* watch = file_watch_start(path, changed, NULL);
  assert(watch);
  run_for(0.3);
  assert(changes == 0);

  write_text(path, "a", "# written in place\n");
  run_for(0.5);
  assert(changes == 1);

  // Saved by replacing the file, then written again.
  write_text(replacement, "w", "width=5\n");
  assert(rename(replacement, path) == 0);
  run_for(0.5);
  assert(changes == 2);
  write_text(path, "a", "# after the replacement\n");
  run_for(0.5);
  assert(changes == 3);

  // Quick writes count once.
  for (int i = 0; i < 3; ++i) write_text(path, "a", "# quick\n");
  run_for(0.5);
  assert(changes == 4);

  // A missing file is picked up once it exists.
  char later[256];
  snprintf(later, sizeof(later), "%s/later", directory);
  int later_changes_before = changes;
  struct file_watch* later_watch = file_watch_start(later, changed, NULL);
  run_for(0.3);
  write_text(later, "w", "width=7\n");
  run_for(1.6);
  assert(changes == later_changes_before + 1);

  // After stop, nothing is reported.
  file_watch_stop(watch);
  file_watch_stop(later_watch);
  int stopped_changes = changes;
  write_text(path, "a", "# after stop\n");
  write_text(later, "a", "# after stop\n");
  run_for(2.5);  // also lets the delayed free run
  assert(changes == stopped_changes);

  unlink(path);
  unlink(later);
  rmdir(directory);
  puts("file watch tests passed");
  return 0;
}
