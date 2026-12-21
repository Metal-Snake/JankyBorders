#pragma once
#include <stdlib.h>
#include "border.h"
#include "hashtable.h"

void windows_update_inactive(struct table* windows);
void windows_update_active(struct table* windows);
void windows_update_all(struct table* windows);
void windows_update_notifications(struct table* windows);

void windows_hide_all(struct table* windows);
void windows_window_update(struct table* windows, uint32_t wid);
void windows_window_resize(struct table* windows, uint32_t wid);
void windows_window_hide(struct table* windows, uint32_t wid);
void windows_window_unhide(struct table* windows, uint32_t wid);
void windows_dock_animation_begin(struct table* windows, uint32_t animation_id);
void windows_dock_animation_end(struct table* windows, uint32_t animation_id);
// Frames to watch a new window, and a window after a focus change in its
// application, which comes just before Finder zooms a closing window.
#define ZOOM_WATCH_OPEN_TICKS 20
#define ZOOM_WATCH_CLOSE_TICKS 20
void windows_watch_zoom(uint32_t wid, int ticks);
// Returns true when the move took the window to another Space, e.g. onto
// another display, so the caller can schedule the follow-up refreshes.
bool windows_window_move(struct table* windows, uint32_t wid);
bool windows_window_create(struct table* windows, uint32_t wid, uint64_t sid);
// borders flash: colour, number of blinks and length of one blink (on and
// off) in milliseconds, set in the config file.
#define FLASH_DEFAULT_COUNT 3
#define FLASH_DEFAULT_BLINK_MS 300
struct flash_settings {
  struct color_style color;
  int count;
  int blink_ms;
};
void windows_set_flash_settings(const struct flash_settings* settings);

// Lets the border of the focused window blink, in color or (NULL) in the
// colour of the flash settings.
void windows_flash_focused(struct table* windows,
                           const struct color_style* color);

// Recomputes the settings of each window from the rules of its application
// (after the settings for all windows or the rules changed).
void windows_refresh_app_rules(struct table* windows);
void windows_border_apply_app_rule(struct border* border);

bool windows_window_destroy(struct table* windows, uint32_t wid, uint64_t sid);

void windows_add_existing_windows(struct table* windows);
void windows_draw_borders_on_current_spaces(struct table* windows);
void windows_refresh_after_space_change(struct table* windows,
                                        bool final_retry);
enum windows_focus_refresh_result {
  WINDOWS_FOCUS_REFRESH_APPLIED,
  WINDOWS_FOCUS_REFRESH_HELD,
  WINDOWS_FOCUS_REFRESH_CLEARED,
};
void windows_focus_probe_reset(void);
enum windows_focus_refresh_result windows_refresh_active_window(
    struct table* windows,
    bool allow_clear);
void windows_recreate_all_borders(struct table* windows);
void windows_adaptive_mode_changed(struct table* windows,
                                   enum adaptive_color_mode previous,
                                   enum adaptive_color_mode current);
void windows_adaptive_refresh_active(struct table* windows);
void windows_adaptive_space_change_started(struct table* windows);
