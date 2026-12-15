#pragma once
#include <stdint.h>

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
