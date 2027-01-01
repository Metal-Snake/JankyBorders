#pragma once

#define EVENT_WINDOW_UPDATE  723

#define EVENT_WINDOW_CLOSE   804
#define EVENT_WINDOW_MOVE    806
#define EVENT_WINDOW_RESIZE  807
#define EVENT_WINDOW_REORDER 808
#define EVENT_WINDOW_LEVEL   811
#define EVENT_WINDOW_UNHIDE  815
#define EVENT_WINDOW_HIDE    816

#define EVENT_WINDOW_TITLE   1322
#define EVENT_WINDOW_CREATE  1325
#define EVENT_WINDOW_DESTROY 1326
// A WindowServer window animation (minimize, restore, full screen) begins
// or ends; the payload starts with a uint32_t id shared by both events.
#define EVENT_ANIMATION_BEGIN 1327
#define EVENT_ANIMATION_END   1328

#define EVENT_SPACE_CHANGE   1401

#define EVENT_FRONT_CHANGE   1508

void events_register(int cid);
void events_schedule_space_refresh(void);
void events_workspace_did_activate(void);
// The front application's accessibility API reports that its focused window
// changed; see close_observer_watch_application.
void events_focused_window_changed(void);
