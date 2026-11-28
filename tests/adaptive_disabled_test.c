// Checks that adaptive_color=active|focus is rejected while the option is
// disabled (ADAPTIVE_COLOR_ENABLED=0, the default build). The other safety
// tests are built with ADAPTIVE_COLOR_ENABLED=1, so the disabled code path
// itself stays covered.
#include <assert.h>
#include <stdio.h>
#include "border.h"
#include "hashtable.h"
#include "parse.h"

#if ADAPTIVE_COLOR_ENABLED
#error "adaptive_disabled_test must be built without ADAPTIVE_COLOR_ENABLED"
#endif

// Globals that parse.c expects from main.c.
bool g_blacklist_enabled = false;
struct table g_blacklist;
bool g_whitelist_enabled = false;
struct table g_whitelist;

int main(void) {
  struct settings settings = { .adaptive_color = ADAPTIVE_COLOR_MODE_OFF };

  char* adaptive_active[] = { "adaptive_color=active" };
  assert(parse_settings(&settings, 1, adaptive_active) == 0);
  assert(settings.adaptive_color == ADAPTIVE_COLOR_MODE_OFF);

  char* adaptive_focus[] = { "adaptive_color=focus" };
  assert(parse_settings(&settings, 1, adaptive_focus) == 0);
  assert(settings.adaptive_color == ADAPTIVE_COLOR_MODE_OFF);

  // Turning it off stays valid, so existing configurations keep working.
  char* adaptive_off[] = { "adaptive_color=off" };
  assert(parse_settings(&settings, 1, adaptive_off)
         == BORDER_UPDATE_MASK_ADAPTIVE);
  assert(settings.adaptive_color == ADAPTIVE_COLOR_MODE_OFF);

  puts("adaptive disabled tests passed");
  return 0;
}
