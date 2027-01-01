#pragma once
#include <stdint.h>
#include <sys/types.h>

// On macOS 27 WindowServer fades a closing window out over roughly 170 ms
// and only then sends the SkyLight close and destroy notifications, so the
// border stayed fully visible for about 0.3 s after the window began to
// disappear. The application reports the window's accessibility element
// destroyed about 50 ms before the fade, so the border of the focused window
// is hidden on that notification instead (idea from TYZRPVX/JankyBorders
// 83b2f92).
//
// Watches the window wid (the focused one) for that notification; 0 stops
// watching. It also starts a zoom watch (see windows_watch_zoom) when the
// focus inside the application changes or the window's close button is
// clicked, which come just before Finder zooms a closing window into its
// folder icon. Does nothing without the accessibility permission, then the
// SkyLight notifications remain the only signal. Main thread only.
void close_observer_track(uint32_t wid);

// Observes application pid (one at a time; close_observer_track moves it to
// the focused window's application) for changes of its focused window, and
// then refreshes the focus (events_focused_window_changed). Called for the
// front application when it reports no focused window, such as Finder with
// the Desktop focused, so a click back into one of its windows is seen too.
// Does nothing without the accessibility permission. Main thread only.
void close_observer_watch_application(pid_t pid);
