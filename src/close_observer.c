#include "close_observer.h"
#include "border.h"
#include "events.h"
#include "hashtable.h"
#include "misc/ax.h"
#include "misc/extern.h"
#include "misc/helpers.h"
#include "windows.h"
#include <pthread.h>

extern struct table g_windows;

// An application may report a window element destroyed without closing the
// window (e.g. when it rebuilds its accessibility tree). The border is then
// shown again after this time, unless SkyLight destroyed it meanwhile.
#define CLOSE_OBSERVER_RECHECK_MS 1000

// Used on the main thread only: the observer's run loop source is on the
// main run loop, and focus changes are committed on the main thread.
static struct {
  pid_t pid;
  AXObserverRef observer;
  AXUIElementRef window;
  // The window's close button: it reports a value change when it is
  // clicked, just before Finder zooms the window into its folder icon.
  AXUIElementRef close_button;
  uint32_t wid;
} watched;

static void close_observer_unwatch_window(void) {
  if (watched.close_button) {
    if (watched.observer) {
      AXObserverRemoveNotification(watched.observer,
                                   watched.close_button,
                                   kAXValueChangedNotification);
    }
    CFRelease(watched.close_button);
    watched.close_button = NULL;
  }
  if (watched.window) {
    if (watched.observer) {
      AXObserverRemoveNotification(watched.observer,
                                   watched.window,
                                   kAXUIElementDestroyedNotification);
    }
    CFRelease(watched.window);
    watched.window = NULL;
  }
  watched.wid = 0;
}

static void close_observer_remove_observer(void) {
  close_observer_unwatch_window();
  if (watched.observer) {
    CFRunLoopRemoveSource(CFRunLoopGetMain(),
                          AXObserverGetRunLoopSource(watched.observer),
                          kCFRunLoopDefaultMode);
    CFRelease(watched.observer);
    watched.observer = NULL;
  }
  watched.pid = 0;
}

static void close_observer_schedule_recheck(uint32_t wid) {
  // Only the window id is captured: a border destroyed in the meantime is
  // simply no longer in the table.
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
                               CLOSE_OBSERVER_RECHECK_MS * NSEC_PER_MSEC),
                 dispatch_get_main_queue(), ^{
    uint32_t target_wid = wid;
    struct border* border = table_find(&g_windows, &target_wid);
    if (!border) return;

    pthread_mutex_lock(&border->mutex);
    bool was_closing = border->closing;
    border->closing = false;
    pthread_mutex_unlock(&border->mutex);
    // A window that is only ordered out (many applications keep closed
    // windows) keeps its border hidden; SkyLight's unhide event shows it.
    bool ordered_in = false;
    if (SLSWindowIsOrderedIn(SLSMainConnectionID(), wid, &ordered_in)
            != kCGErrorSuccess) {
      ordered_in = false;
    }
    if (was_closing && ordered_in) {
      debug("Window Not Closed: %u\n", wid);
      border->needs_redraw = true;
      border_update(border, true);
    }
  });
}

static void close_observer_callback(AXObserverRef observer,
                                    AXUIElementRef element,
                                    CFStringRef notification,
                                    void* context) {
  (void)observer;
  (void)element;
  if (CFStringCompare(notification,
                      kAXFocusedWindowChangedNotification,
                      0) == kCFCompareEqualTo) {
    events_focused_window_changed();
    return;
  }
  // The focus leaves a window closed with a key, and the close button of a
  // window closed with the mouse changes its value, just before Finder zooms
  // the window into its folder icon (see windows_watch_zoom).
  if (CFStringCompare(notification,
                      kAXFocusedUIElementChangedNotification,
                      0) == kCFCompareEqualTo
      || CFStringCompare(notification,
                         kAXValueChangedNotification,
                         0) == kCFCompareEqualTo) {
    if (watched.wid) windows_watch_zoom(watched.wid, ZOOM_WATCH_CLOSE_TICKS);
    return;
  }
  if (CFStringCompare(notification,
                      kAXUIElementDestroyedNotification,
                      0) != kCFCompareEqualTo) {
    return;
  }

  uint32_t wid = (uint32_t)(uintptr_t)context;
  if (wid == watched.wid) close_observer_unwatch_window();

  struct border* border = table_find(&g_windows, &wid);
  if (!border) return;

  debug("Window Closing: %u\n", wid);
  pthread_mutex_lock(&border->mutex);
  border->closing = true;
  pthread_mutex_unlock(&border->mutex);
  border_hide(border);
  close_observer_schedule_recheck(wid);
}

// The accessibility element of window wid of the application app: usually
// its focused window, else searched among all its windows.
static AXUIElementRef close_observer_copy_window(AXUIElementRef app,
                                                 uint32_t wid) {
  CFTypeRef focused = NULL;
  if (AXUIElementCopyAttributeValue(app,
                                    kAXFocusedWindowAttribute,
                                    &focused) == kAXErrorSuccess
      && focused) {
    uint32_t focused_wid = 0;
    _AXUIElementGetWindow(focused, &focused_wid);
    if (focused_wid == wid) return (AXUIElementRef)focused;
    CFRelease(focused);
  }

  CFTypeRef windows = NULL;
  if (AXUIElementCopyAttributeValue(app,
                                    kAXWindowsAttribute,
                                    &windows) != kAXErrorSuccess
      || !windows) {
    return NULL;
  }

  AXUIElementRef match = NULL;
  if (CFGetTypeID(windows) == CFArrayGetTypeID()) {
    CFIndex count = CFArrayGetCount(windows);
    for (CFIndex i = 0; i < count && !match; ++i) {
      CFTypeRef candidate = CFArrayGetValueAtIndex(windows, i);
      uint32_t candidate_wid = 0;
      _AXUIElementGetWindow(candidate, &candidate_wid);
      if (candidate_wid == wid) match = (AXUIElementRef)CFRetain(candidate);
    }
  }
  CFRelease(windows);
  return match;
}

// One observer per application, with its application-wide notifications;
// a new one when the focus moves to another application. Returns false
// when there is none for pid.
static bool close_observer_observe(pid_t pid) {
  if (pid <= 0) return false;
  if (pid == watched.pid) return watched.observer != NULL;

  close_observer_remove_observer();
  AXObserverRef observer = NULL;
  if (AXObserverCreate(pid, close_observer_callback, &observer)
          != kAXErrorSuccess
      || !observer) {
    return false;
  }
  CFRunLoopAddSource(CFRunLoopGetMain(),
                     AXObserverGetRunLoopSource(observer),
                     kCFRunLoopDefaultMode);
  watched.observer = observer;
  watched.pid = pid;

  // A hanging application must not block borders: every call waits at most
  // AX_MESSAGING_TIMEOUT_SECONDS. Removed together with the observer.
  AXUIElementRef app = AXUIElementCreateApplication(pid);
  if (!app) return true;
  AXUIElementSetMessagingTimeout(app, AX_MESSAGING_TIMEOUT_SECONDS);
  AXObserverAddNotification(watched.observer,
                            app,
                            kAXFocusedUIElementChangedNotification,
                            NULL);
  AXObserverAddNotification(watched.observer,
                            app,
                            kAXFocusedWindowChangedNotification,
                            NULL);
  CFRelease(app);
  return true;
}

void close_observer_watch_application(pid_t pid) {
  if (!g_a11y || !AXIsProcessTrusted()) return;
  if (pid != watched.pid) close_observer_unwatch_window();
  close_observer_observe(pid);
}

void close_observer_track(uint32_t wid) {
  if (wid && wid == watched.wid) return;
  close_observer_unwatch_window();
  if (!wid || !g_a11y || !AXIsProcessTrusted()) return;

  int cid = SLSMainConnectionID();
  int wid_cid = 0;
  pid_t pid = 0;
  if (SLSGetWindowOwner(cid, wid, &wid_cid) != kCGErrorSuccess
      || !wid_cid
      || SLSConnectionGetPID(wid_cid, &pid) != kCGErrorSuccess
      || pid <= 0) {
    return;
  }

  if (!close_observer_observe(pid)) return;

  AXUIElementRef app = AXUIElementCreateApplication(pid);
  if (!app) return;
  AXUIElementSetMessagingTimeout(app, AX_MESSAGING_TIMEOUT_SECONDS);
  AXUIElementRef window = close_observer_copy_window(app, wid);
  CFRelease(app);
  if (!window) return;

  AXUIElementSetMessagingTimeout(window, AX_MESSAGING_TIMEOUT_SECONDS);
  if (AXObserverAddNotification(watched.observer,
                                window,
                                kAXUIElementDestroyedNotification,
                                (void*)(uintptr_t)wid) != kAXErrorSuccess) {
    CFRelease(window);
    return;
  }
  watched.window = window;
  watched.wid = wid;

  CFTypeRef close_button = NULL;
  if (AXUIElementCopyAttributeValue(window,
                                    kAXCloseButtonAttribute,
                                    &close_button) == kAXErrorSuccess
      && close_button) {
    if (CFGetTypeID(close_button) == AXUIElementGetTypeID()
        && AXObserverAddNotification(watched.observer,
                                     (AXUIElementRef)close_button,
                                     kAXValueChangedNotification,
                                     (void*)(uintptr_t)wid)
           == kAXErrorSuccess) {
      watched.close_button = (AXUIElementRef)close_button;
    } else {
      CFRelease(close_button);
    }
  }
}
