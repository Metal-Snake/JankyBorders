#pragma once
// The macOS appearance (dark or light mode) and its changes.
#include <stdbool.h>

// True while macOS uses dark mode (also when it was switched automatically).
bool appearance_is_dark(void);

typedef void (*appearance_callback)(void);

// Calls callback on the main queue when macOS switches between dark and
// light mode. The callback should still compare the mode itself.
void appearance_observe(appearance_callback callback);
