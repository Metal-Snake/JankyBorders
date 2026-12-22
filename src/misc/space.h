#pragma once
#include "helpers.h"

static inline uint64_t get_active_space_id(int cid) {
  uint32_t count = 0;
  if (CGGetActiveDisplayList(0, NULL, &count) != kCGErrorSuccess) return 0;

  CFStringRef uuid_ref;
  if (count == 1) {
    uint32_t did = 0;
    uint32_t count = 0;
    CGGetActiveDisplayList(1, &did, &count);
    if (count == 1) {
      CFUUIDRef uuid = CGDisplayCreateUUIDFromDisplayID(did);
      if (!uuid) return 0;
      uuid_ref = CFUUIDCreateString(NULL, uuid);
      CFRelease(uuid);
    }
    else {
      printf("[!] ERROR (id): No active display detected!\n");
      return 0;
    }
  } else {
    uuid_ref = SLSCopyActiveMenuBarDisplayIdentifier(cid);
  }

  if (!uuid_ref) return 0;
  uint64_t sid = SLSManagedDisplayGetCurrentSpace(cid, uuid_ref);
  CFRelease(uuid_ref);
  return sid;
}

// SLSSpaceGetType reports 0 for a normal Space and 4 for the Space macOS
// creates for a native-fullscreen window (or a Split View pair).
#define SPACE_TYPE_FULLSCREEN 4

static inline bool space_is_fullscreen(int cid, uint64_t sid) {
  if (!sid || !SLSSpaceGetType) return false;
  return SLSSpaceGetType(cid, sid) == SPACE_TYPE_FULLSCREEN;
}

static inline bool is_space_visible(int cid, uint64_t sid) {
  CFArrayRef displays = SLSCopyManagedDisplays(cid);
  if (!displays) return false;
  uint32_t space_count = CFArrayGetCount(displays);

  for (uint32_t i = 0; i < space_count; i++) {
    if (sid == SLSManagedDisplayGetCurrentSpace(cid,
                           (CFStringRef)CFArrayGetValueAtIndex(displays, i))) {
      CFRelease(displays);
      return true;
    }
  }

  CFRelease(displays);
  return false;
}
