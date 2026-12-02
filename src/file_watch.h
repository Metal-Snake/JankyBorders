#pragma once
// Watches a file for changes, event-driven (no polling), on the main queue.
#include <stdbool.h>

typedef void (*file_watch_callback)(void* context);

struct file_watch;

// Calls callback on the main queue after the file at path was written,
// replaced, created or removed. Changes within a short time are combined
// into one call. Editors that save by replacing the file are followed, and
// a file that does not exist yet is picked up once it is created.
// Returns NULL when out of memory.
struct file_watch* file_watch_start(const char* path,
                                    file_watch_callback callback,
                                    void* context);

// Stops watching and frees the watch. Safe to call with NULL.
void file_watch_stop(struct file_watch* watch);
