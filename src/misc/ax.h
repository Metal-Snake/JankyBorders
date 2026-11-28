#pragma once
#include "extern.h"
#include "helpers.h"

extern void _AXUIElementGetWindow(CFTypeRef window, uint32_t* wid);

// Longest time a single accessibility query may block the main thread, so a
// hanging frontmost app cannot freeze borders.
#define AX_MESSAGING_TIMEOUT_SECONDS 0.25f

static inline bool ax_check_trust(bool silent) {
  if (silent) return AXIsProcessTrusted();
  CFStringRef key =  kAXTrustedCheckOptionPrompt;
  CFDictionaryRef dict = CFDictionaryCreate(kCFAllocatorDefault, (const void**)&key, (const void**)&kCFBooleanTrue, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  bool trusted = AXIsProcessTrustedWithOptions(dict);
  CFRelease(dict);
  return trusted;
}

// The focused window according to the accessibility API (ax_focus=on), or 0
// when it cannot be determined; the caller then uses the WindowServer.
static inline uint32_t ax_get_front_window(int cid) {
  // Without the permission (never granted, or revoked while running) warn
  // once and fall back instead of ending the service. No prompt: borders
  // runs in the background and nobody might see it.
  static bool warned = false;
  if (!AXIsProcessTrusted()) {
    if (!warned) {
      printf("[!] Borders: ax_focus=on needs the accessibility permission; "
             "using the WindowServer to find the focused window instead\n");
      warned = true;
    }
    return 0;
  }
  warned = false;

  ProcessSerialNumber psn = { 0 };
  if (_SLPSGetFrontProcess(&psn) != noErr) return 0;
  int target_cid = 0;
  if (SLSGetConnectionIDForPSN(cid, &psn, &target_cid)
          != kCGErrorSuccess
      || target_cid <= 0) {
    return 0;
  }

  pid_t pid = 0;
  if (SLSConnectionGetPID(target_cid, &pid) != kCGErrorSuccess || pid <= 0) {
    return 0;
  }

  AXUIElementRef app = AXUIElementCreateApplication(pid);
  if (!app) return 0;
  AXUIElementSetMessagingTimeout(app, AX_MESSAGING_TIMEOUT_SECONDS);
  CFTypeRef window = NULL;
  AXError copy_error = AXUIElementCopyAttributeValue(
      app,
      kAXFocusedWindowAttribute,
      &window);
  CFRelease(app);
  if (copy_error != kAXErrorSuccess || !window) {
    if (window) CFRelease(window);
    return 0;
  }
  uint32_t wid = 0;
  _AXUIElementGetWindow(window, &wid);
  CFRelease(window);
  return wid;
}
