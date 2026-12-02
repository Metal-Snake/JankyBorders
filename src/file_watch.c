#include "file_watch.h"
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// Changes within this time are reported once (editors often write a file in
// several steps).
#define FILE_WATCH_DEBOUNCE_MS 150
// How often a missing file is looked for again.
#define FILE_WATCH_RETRY_MS 1000

struct file_watch {
  char path[PATH_MAX];
  file_watch_callback callback;
  void* context;
  dispatch_source_t source;
  // Increased by every change and by stop; a delayed block only acts when
  // the value is still the one it was scheduled with.
  unsigned long generation;
  bool stopped;
};

static void file_watch_arm(struct file_watch* watch);

// Frees a stopped watch once every delayed block that may still look at it
// (debounce and retry) has run; those blocks only read "stopped".
static void file_watch_free_later(struct file_watch* watch) {
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
                               2 * FILE_WATCH_RETRY_MS * NSEC_PER_MSEC),
                 dispatch_get_main_queue(), ^{
    free(watch);
  });
}

static void file_watch_schedule_callback(struct file_watch* watch) {
  unsigned long generation = ++watch->generation;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
                               FILE_WATCH_DEBOUNCE_MS * NSEC_PER_MSEC),
                 dispatch_get_main_queue(), ^{
    if (watch->stopped || watch->generation != generation) return;
    watch->callback(watch->context);
  });
}

static void file_watch_retry_later(struct file_watch* watch) {
  unsigned long generation = watch->generation;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
                               FILE_WATCH_RETRY_MS * NSEC_PER_MSEC),
                 dispatch_get_main_queue(), ^{
    if (watch->stopped || watch->source) return;
    file_watch_arm(watch);
    // The file appeared since: that is a change too.
    if (watch->source && watch->generation == generation) {
      file_watch_schedule_callback(watch);
    }
  });
}

static void file_watch_arm(struct file_watch* watch) {
  int descriptor = open(watch->path, O_EVTONLY);
  if (descriptor < 0) {
    file_watch_retry_later(watch);
    return;
  }

  dispatch_source_t source = dispatch_source_create(
      DISPATCH_SOURCE_TYPE_VNODE, (uintptr_t)descriptor,
      DISPATCH_VNODE_WRITE | DISPATCH_VNODE_EXTEND | DISPATCH_VNODE_DELETE
          | DISPATCH_VNODE_RENAME | DISPATCH_VNODE_ATTRIB,
      dispatch_get_main_queue());
  if (!source) {
    close(descriptor);
    file_watch_retry_later(watch);
    return;
  }
  watch->source = source;

  dispatch_source_set_event_handler(source, ^{
    unsigned long events = dispatch_source_get_data(source);
    file_watch_schedule_callback(watch);
    // Replaced or removed (e.g. an editor saving via rename): watch the new
    // file at the same path from now on.
    if (events & (DISPATCH_VNODE_DELETE | DISPATCH_VNODE_RENAME)) {
      dispatch_source_cancel(source);
    }
  });
  dispatch_source_set_cancel_handler(source, ^{
    close(descriptor);
    dispatch_release(source);
    if (watch->source == source) watch->source = NULL;
    if (watch->stopped) {
      file_watch_free_later(watch);
      return;
    }
    file_watch_arm(watch);
  });
  dispatch_resume(source);
}

struct file_watch* file_watch_start(const char* path,
                                    file_watch_callback callback,
                                    void* context) {
  struct file_watch* watch = calloc(1, sizeof(struct file_watch));
  if (!watch) return NULL;
  snprintf(watch->path, sizeof(watch->path), "%s", path);
  watch->callback = callback;
  watch->context = context;
  file_watch_arm(watch);
  return watch;
}

void file_watch_stop(struct file_watch* watch) {
  if (!watch) return;
  watch->stopped = true;
  watch->generation++;
  if (watch->source) {
    // Freed after the cancel handler has run.
    dispatch_source_cancel(watch->source);
  } else {
    file_watch_free_later(watch);
  }
}
