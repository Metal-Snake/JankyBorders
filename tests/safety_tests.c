#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "border.h"
#include "hashtable.h"
#include "mach.h"
#include "misc/helpers.h"
#include "parse.h"
#include "mode_options.h"
#include "app_rules.h"

bool g_blacklist_enabled = false;
struct table g_blacklist;
bool g_whitelist_enabled = false;
struct table g_whitelist;

static TABLE_HASH_FUNC(hash_string) {
  unsigned long hash = 5381;
  char c;
  while ((c = *((char*)key++))) hash = ((hash << 5) + hash) + c;
  return hash;
}

static TABLE_COMPARE_FUNC(compare_string) {
  return strcmp(key_a, key_b) == 0;
}

static void test_argument_codec(void) {
  char* source[] = { "width=7", "order=above" };
  void* payload = NULL;
  uint32_t payload_size = 0;
  assert(mach_encode_arguments(2, source, &payload, &payload_size));
  assert(payload_size == strlen(source[0]) + strlen(source[1]) + 3);
  assert(((char*)payload)[payload_size - 1] == '\0');
  assert(((char*)payload)[payload_size - 2] == '\0');

  char** decoded = NULL;
  int count = 0;
  assert(mach_decode_arguments(payload, payload_size, &decoded, &count));
  assert(count == 2);
  assert(strcmp(decoded[0], source[0]) == 0);
  assert(strcmp(decoded[1], source[1]) == 0);
  free(decoded);
  free(payload);

  char missing_sentinel[] = { 'x', '\0' };
  char legacy_one_argument[] = { 'x', '\0', '\0', 'y' };
  char invalid_trailing_data[] = { 'x', '\0', '\0', 'y', 'z' };
  char missing_nul[] = { 'x', 'y', 'z' };
  char empty[] = { '\0', '\0', '\0' };
  assert(!mach_decode_arguments(missing_sentinel,
                                sizeof(missing_sentinel),
                                &decoded,
                                &count));
  assert(mach_decode_arguments(legacy_one_argument,
                               sizeof(legacy_one_argument),
                               &decoded,
                               &count));
  assert(count == 1);
  assert(strcmp(decoded[0], "x") == 0);
  free(decoded);
  assert(!mach_decode_arguments(invalid_trailing_data,
                                sizeof(invalid_trailing_data),
                                &decoded,
                                &count));
  assert(!mach_decode_arguments(missing_nul,
                                sizeof(missing_nul),
                                &decoded,
                                &count));
  assert(!mach_decode_arguments(empty, sizeof(empty), &decoded, &count));
  assert(!mach_encode_arguments(0, source, &payload, &payload_size));

  char legacy_two_arguments[] = {
    'w', 'i', 'd', 't', 'h', '=', '7', '\0',
    'o', 'r', 'd', 'e', 'r', '=', 'a', 'b', 'o', 'v', 'e', '\0',
    '\0', (char)0xa5, (char)0x5a
  };
  assert(mach_decode_arguments(legacy_two_arguments,
                               sizeof(legacy_two_arguments),
                               &decoded,
                               &count));
  assert(count == 2);
  assert(strcmp(decoded[0], "width=7") == 0);
  assert(strcmp(decoded[1], "order=above") == 0);
  free(decoded);

  unsigned int state = 0x13579bdfU;
  for (size_t length = 0; length < 512; ++length) {
    char* fuzz = malloc(length ? length : 1);
    assert(fuzz);
    for (size_t i = 0; i < length; ++i) {
      state = state * 1103515245U + 12345U;
      fuzz[i] = (char)(state >> 24);
    }
    decoded = NULL;
    count = 0;
    if (mach_decode_arguments(fuzz, (uint32_t)length, &decoded, &count)) {
      assert(count > 0);
      free(decoded);
    }
    free(fuzz);
  }
}

static void test_outer_mach_validation(void) {
  char payload_data[] = { 'x', '\0', '\0' };
  struct mach_message message = { 0 };
  message.header.msgh_bits = MACH_MSGH_BITS_COMPLEX;
  message.header.msgh_size = sizeof(message);
  message.msgh_descriptor_count = 1;
  message.descriptor.address = payload_data;
  message.descriptor.size = sizeof(payload_data);
  message.descriptor.type = MACH_MSG_OOL_DESCRIPTOR;

  void* payload = NULL;
  uint32_t payload_size = 0;
  assert(mach_message_get_payload(&message,
                                  sizeof(message),
                                  &payload,
                                  &payload_size));
  assert(payload == payload_data);
  assert(payload_size == sizeof(payload_data));

  message.header.msgh_size--;
  assert(!mach_message_get_payload(&message,
                                   sizeof(message),
                                   &payload,
                                   &payload_size));
  message.header.msgh_size = sizeof(message);
  message.msgh_descriptor_count = 2;
  assert(!mach_message_get_payload(&message,
                                   sizeof(message),
                                   &payload,
                                   &payload_size));
  message.msgh_descriptor_count = 1;
  message.descriptor.size = MACH_MESSAGE_MAX_PAYLOAD + 1U;
  assert(mach_message_get_payload(&message,
                                  sizeof(message),
                                  &payload,
                                  &payload_size));
  char minimal[] = { 'x', '\0', '\0' };
  char** oversized_arguments = NULL;
  int oversized_count = 0;
  assert(!mach_decode_arguments(minimal,
                                MACH_MESSAGE_MAX_PAYLOAD + 1U,
                                &oversized_arguments,
                                &oversized_count));
}

static void test_invalid_mach_message_cleanup(void) {
  mach_port_t task = mach_task_self();
  mach_port_t receive_port = MACH_PORT_NULL;
  mach_port_t tracked_port = MACH_PORT_NULL;
  assert(mach_port_allocate(task,
                            MACH_PORT_RIGHT_RECEIVE,
                            &receive_port) == KERN_SUCCESS);
  assert(mach_port_insert_right(task,
                                receive_port,
                                receive_port,
                                MACH_MSG_TYPE_MAKE_SEND) == KERN_SUCCESS);
  assert(mach_port_allocate(task,
                            MACH_PORT_RIGHT_RECEIVE,
                            &tracked_port) == KERN_SUCCESS);
  assert(mach_port_insert_right(task,
                                tracked_port,
                                tracked_port,
                                MACH_MSG_TYPE_MAKE_SEND) == KERN_SUCCESS);

  mach_port_urefs_t initial_refs = 0;
  assert(mach_port_get_refs(task,
                            tracked_port,
                            MACH_PORT_RIGHT_SEND,
                            &initial_refs) == KERN_SUCCESS);

  struct invalid_message {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t descriptors[2];
  } outgoing = { 0 };
  outgoing.header.msgh_bits = MACH_MSGH_BITS_COMPLEX
                              | MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
  outgoing.header.msgh_size = sizeof(outgoing);
  outgoing.header.msgh_remote_port = receive_port;
  outgoing.body.msgh_descriptor_count = 2;
  for (size_t i = 0; i < 2; ++i) {
    outgoing.descriptors[i].name = tracked_port;
    outgoing.descriptors[i].disposition = MACH_MSG_TYPE_COPY_SEND;
    outgoing.descriptors[i].type = MACH_MSG_PORT_DESCRIPTOR;
  }
  assert(mach_msg(&outgoing.header,
                  MACH_SEND_MSG,
                  sizeof(outgoing),
                  0,
                  MACH_PORT_NULL,
                  MACH_MSG_TIMEOUT_NONE,
                  MACH_PORT_NULL) == KERN_SUCCESS);

  union {
    struct invalid_message message;
    uint8_t storage[sizeof(struct invalid_message)
                    + sizeof(mach_msg_max_trailer_t)];
  } incoming = { 0 };
  assert(mach_msg(&incoming.message.header,
                  MACH_RCV_MSG,
                  0,
                  sizeof(incoming),
                  receive_port,
                  MACH_MSG_TIMEOUT_NONE,
                  MACH_PORT_NULL) == KERN_SUCCESS);

  mach_port_urefs_t received_refs = 0;
  assert(mach_port_get_refs(task,
                            tracked_port,
                            MACH_PORT_RIGHT_SEND,
                            &received_refs) == KERN_SUCCESS);
  assert(received_refs == initial_refs + 2);

  void* payload = NULL;
  uint32_t payload_size = 0;
  assert(!mach_message_get_payload(&incoming.message,
                                   incoming.message.header.msgh_size,
                                   &payload,
                                   &payload_size));
  mach_destroy_received_message(&incoming.message,
                                incoming.message.header.msgh_size);

  mach_port_urefs_t cleaned_refs = 0;
  assert(mach_port_get_refs(task,
                            tracked_port,
                            MACH_PORT_RIGHT_SEND,
                            &cleaned_refs) == KERN_SUCCESS);
  assert(cleaned_refs == initial_refs);
  assert(mach_port_deallocate(task, tracked_port) == KERN_SUCCESS);
  assert(mach_port_mod_refs(task,
                            tracked_port,
                            MACH_PORT_RIGHT_RECEIVE,
                            -1) == KERN_SUCCESS);
  assert(mach_port_deallocate(task, receive_port) == KERN_SUCCESS);
  assert(mach_port_mod_refs(task,
                            receive_port,
                            MACH_PORT_RIGHT_RECEIVE,
                            -1) == KERN_SUCCESS);
}

static void test_owned_mach_port_cleanup(void) {
  ipc_space_t task = mach_task_self();
  mach_port_t port = MACH_PORT_NULL;
  assert(mach_port_allocate(task,
                            MACH_PORT_RIGHT_RECEIVE,
                            &port) == KERN_SUCCESS);
  assert(mach_port_insert_right(task,
                                port,
                                port,
                                MACH_MSG_TYPE_MAKE_SEND) == KERN_SUCCESS);
  mach_port_t original_name = port;
  mach_dispose_port(task, &port);
  assert(port == MACH_PORT_NULL);

  mach_port_type_t type = 0;
  assert(mach_port_type(task, original_name, &type) == KERN_INVALID_NAME);
}

static void test_filter_scope(void) {
  assert(table_init(&g_blacklist, 4, hash_string, compare_string));
  assert(table_init(&g_whitelist, 4, hash_string, compare_string));

  // The lists come from the config file (parse_filter_list); as options
  // on the command line or in a theme they are ignored with a warning.
  assert(parse_filter_list(true, "Safari,Mail"));
  assert(g_blacklist_enabled);
  assert(table_find(&g_blacklist, "Safari"));
  assert(table_find(&g_blacklist, "Mail"));
  assert(parse_filter_list(false, ""));
  assert(!g_whitelist_enabled);

  struct settings settings = { 0 };
  char* filter[] = { "blacklist=Ghostty" };
  g_parse_quiet = true;
  uint32_t mask = parse_settings(&settings, 1, filter);
  g_parse_quiet = false;
  assert(mask == 0);
  assert(table_find(&g_blacklist, "Safari"));
  assert(!table_find(&g_blacklist, "Ghostty"));

  char* override_arguments[] = {
    "blacklist=Ghostty", "width=7", "apply-to=42"
  };
  struct settings override = { .border_width = 4.f };
  g_parse_quiet = true;
  mask = parse_settings_override(&override, 3, override_arguments);
  g_parse_quiet = false;
  assert(mask & BORDER_UPDATE_MASK_ALL);
  assert(override.border_width == 7.f);
  assert(override.apply_to == 0);
  assert(!table_find(&g_blacklist, "Ghostty"));
  assert(!parse_settings_contains_global_control(3, override_arguments));
  assert(parse_settings_apply_target(3, override_arguments) == 42);
  assert(parse_settings_scope_is_valid(3, override_arguments));

  // corner_fill is a per-window drawing option: valid globally and with
  // apply-to, strict on/off values only.
  struct settings corner_settings = { .corner_fill = false };
  char* corner_fill_on[] = { "corner_fill=on" };
  assert(parse_settings(&corner_settings, 1, corner_fill_on)
         & BORDER_UPDATE_MASK_ALL);
  assert(corner_settings.corner_fill);
  char* corner_fill_off[] = { "corner_fill=off" };
  assert(parse_settings(&corner_settings, 1, corner_fill_off)
         & BORDER_UPDATE_MASK_ALL);
  assert(!corner_settings.corner_fill);
  char* corner_fill_invalid[] = { "corner_fill=yes" };
  assert(parse_settings(&corner_settings, 1, corner_fill_invalid) == 0);
  assert(!corner_settings.corner_fill);
  char* corner_fill_override[] = { "corner_fill=on", "apply-to=42" };
  assert(!parse_settings_contains_global_control(2, corner_fill_override));
  assert(parse_settings_scope_is_valid(2, corner_fill_override));
  assert(parse_settings_override(&corner_settings, 1, corner_fill_on)
         & BORDER_UPDATE_MASK_ALL);
  assert(corner_settings.corner_fill);

  // reset is accepted globally (the message handler performs it) and is a
  // process-wide control, so it cannot target one window.
  struct settings reset_settings = { 0 };
  char* reset_arguments[] = { "reset", "width=3" };
  assert(parse_settings(&reset_settings, 2, reset_arguments)
         & BORDER_UPDATE_MASK_RECREATE_ALL);
  assert(reset_settings.border_width == 3.f);
  char* reset_override[] = { "reset", "apply-to=42" };
  assert(parse_settings_contains_global_control(2, reset_override));
  assert(!parse_settings_scope_is_valid(2, reset_override));

  // dark:/light: options are only checked by the parser (the message
  // handler stores them); only appearance options may depend on the mode.
  struct settings mode_settings = { .border_width = 4.f };
  char* mode_valid[] = { "dark:width=7", "light:active_color=0xff112233" };
  assert(parse_settings(&mode_settings, 2, mode_valid)
         == BORDER_UPDATE_MASK_SETTING);
  assert(mode_settings.border_width == 4.f);
  char* mode_invalid[] = { "dark:width=abc" };
  assert(parse_settings(&mode_settings, 1, mode_invalid) == 0);
  char* mode_not_allowed[] = { "dark:blacklist=ModeOnlyApp", "light:hidpi=on" };
  assert(parse_settings(&mode_settings, 2, mode_not_allowed) == 0);
  assert(!table_find(&g_blacklist, "ModeOnlyApp"));
  char* mode_override[] = { "dark:width=7", "apply-to=42" };
  assert(parse_settings_contains_global_control(2, mode_override));
  assert(!parse_settings_scope_is_valid(2, mode_override));

  enum appearance_mode mode;
  const char* option = NULL;
  assert(mode_option_split("light:width=2", &mode, &option));
  assert(mode == APPEARANCE_MODE_LIGHT && strcmp(option, "width=2") == 0);
  assert(!mode_option_split("width=2", &mode, &option));
  // One value per key: repeated options replace each other, so the list
  // cannot grow without limit.
  struct mode_options list = { 0 };
  for (int i = 0; i < 40; ++i) assert(mode_options_add(&list, "width=1"));
  assert(list.count == 1);
  assert(mode_options_add(&list, "active_color=0xff112233"));
  assert(mode_options_add(&list, "width=7"));
  assert(list.count == 2);
  assert(strcmp(list.options[1], "width=7") == 0);
  assert(mode_options_remove_key(&list, "width=3"));
  assert(list.count == 1);
  assert(!mode_options_remove_key(&list, "width=3"));
  assert(mode_option_same_key("active_color=0x1", "active_color=0x2"));
  assert(!mode_option_same_key("active_color=0x1", "inactive_color=0x1"));
  mode_options_clear(&list);
  assert(list.count == 0 && !list.options);

  // app:<name>:<option>: checked by the parser, stored by the handler.
  char app_name[APP_NAME_MAX];
  const char* app_option = NULL;
  assert(app_option_split("app:Google Chrome:width=3", app_name,
                          sizeof(app_name), &app_option));
  assert(strcmp(app_name, "Google Chrome") == 0);
  assert(strcmp(app_option, "width=3") == 0);
  assert(!app_option_split("app::width=3", app_name, sizeof(app_name),
                           &app_option));
  assert(!app_option_split("app:Terminal", app_name, sizeof(app_name),
                           &app_option));
  assert(!app_option_split("app:Terminal:", app_name, sizeof(app_name),
                           &app_option));
  assert(!app_option_split("width=3", app_name, sizeof(app_name),
                           &app_option));

  struct settings app_check = { .border_width = 4.f };
  char* app_valid[] = { "app:Terminal:width=7",
                        "app:Safari:active_color=0xff112233" };
  assert(parse_settings(&app_check, 2, app_valid)
         == BORDER_UPDATE_MASK_SETTING);
  assert(app_check.border_width == 4.f);
  char* app_invalid[] = { "app:Terminal:width=abc",
                          "app:Terminal:blacklist=Safari", "app::width=3" };
  assert(parse_settings(&app_check, 3, app_invalid) == 0);
  char* app_override[] = { "app:Terminal:width=7", "apply-to=42" };
  assert(parse_settings_contains_global_control(2, app_override));
  assert(!parse_settings_scope_is_valid(2, app_override));

  // Stored rules: one value per option, applied on top of settings.
  struct settings app_settings = { .border_width = 4.f };
  assert(!app_rules_apply("Terminal", &app_settings));
  assert(app_rules_add("Terminal", "width=7"));
  assert(app_rules_add("Terminal", "width=9"));
  assert(app_rules_add("Safari", "width=2"));
  assert(app_rules_apply("Terminal", &app_settings));
  assert(app_settings.border_width == 9.f);
  assert(!app_rules_apply("Finder", &app_settings));
  assert(!app_rules_apply("", &app_settings));
  app_rules_clear();
  struct settings after_clear = { .border_width = 4.f };
  assert(!app_rules_apply("Terminal", &after_clear));
  assert(after_clear.border_width == 4.f);

  // borders flash: a command checked by the parser, carried out by the
  // handler. Its colour, count and length live in the config file.
  struct settings flash_settings = { 0 };
  char* flash_valid[] = { "flash", "flash=0xffff3b30",
                          "flash=glow(0xff00ffd5)" };
  assert(parse_settings(&flash_settings, 3, flash_valid)
         == BORDER_UPDATE_MASK_SETTING);
  char* flash_invalid[] = { "flash=red" };
  assert(parse_settings(&flash_settings, 1, flash_invalid) == 0);
  char* flash_color[] = { "flash_color=0xffff9500" };  // not an option
  assert(parse_settings(&flash_settings, 1, flash_color) == 0);
  struct color_style flash_style;
  assert(parse_color_value("0xffff9500", &flash_style));
  assert(flash_style.stype == COLOR_STYLE_SOLID);
  assert(flash_style.colors[0] == 0xffff9500);
  assert(parse_color_value("glow(gradient(top=0xff000000,bottom=0xffffffff))",
                           &flash_style));
  assert(flash_style.glow && flash_style.stype == COLOR_STYLE_GRADIENT);
  assert(!parse_color_value("red", &flash_style));
  char* flash_override[] = { "flash", "apply-to=42" };
  assert(parse_settings_contains_global_control(2, flash_override));
  assert(!parse_settings_scope_is_valid(2, flash_override));

  char* active_only_override[] = { "active_only=on", "apply-to=42" };
  assert(parse_settings_contains_global_control(2, active_only_override));
  assert(!parse_settings_scope_is_valid(2, active_only_override));

  struct settings local_override = { .active_only = false };
  char* active_only_update[] = { "active_only=on" };
  assert(parse_settings_override(&local_override, 1, active_only_update) == 0);
  assert(!local_override.active_only);

  char* adaptive_active[] = { "adaptive_color=active" };
  mask = parse_settings(&settings, 1, adaptive_active);
  assert(mask == BORDER_UPDATE_MASK_ADAPTIVE);
  assert(settings.adaptive_color == ADAPTIVE_COLOR_MODE_ACTIVE);

  char* adaptive_focus[] = { "adaptive_color=focus" };
  mask = parse_settings(&settings, 1, adaptive_focus);
  assert(mask == BORDER_UPDATE_MASK_ADAPTIVE);
  assert(settings.adaptive_color == ADAPTIVE_COLOR_MODE_FOCUS);
  assert(adaptive_color_mode_is_enabled(settings.adaptive_color));
  assert(adaptive_color_mode_transition_for(ADAPTIVE_COLOR_MODE_OFF,
                                            ADAPTIVE_COLOR_MODE_OFF)
         == ADAPTIVE_COLOR_TRANSITION_NONE);
  assert(adaptive_color_mode_transition_for(ADAPTIVE_COLOR_MODE_OFF,
                                            ADAPTIVE_COLOR_MODE_ACTIVE)
         == ADAPTIVE_COLOR_TRANSITION_RESET_AND_REFRESH);
  assert(adaptive_color_mode_transition_for(ADAPTIVE_COLOR_MODE_OFF,
                                            ADAPTIVE_COLOR_MODE_FOCUS)
         == ADAPTIVE_COLOR_TRANSITION_RESET_AND_REFRESH);
  assert(adaptive_color_mode_transition_for(ADAPTIVE_COLOR_MODE_ACTIVE,
                                            ADAPTIVE_COLOR_MODE_FOCUS)
         == ADAPTIVE_COLOR_TRANSITION_RESET_AND_REFRESH);
  assert(adaptive_color_mode_transition_for(ADAPTIVE_COLOR_MODE_FOCUS,
                                            ADAPTIVE_COLOR_MODE_ACTIVE)
         == ADAPTIVE_COLOR_TRANSITION_RESET_AND_REFRESH);
  assert(adaptive_color_mode_transition_for(ADAPTIVE_COLOR_MODE_FOCUS,
                                            ADAPTIVE_COLOR_MODE_OFF)
         == ADAPTIVE_COLOR_TRANSITION_RESET);

  char* adaptive_last_wins[] = {
    "adaptive_color=active", "adaptive_color=focus"
  };
  mask = parse_settings(&settings, 2, adaptive_last_wins);
  assert(mask == BORDER_UPDATE_MASK_ADAPTIVE);
  assert(settings.adaptive_color == ADAPTIVE_COLOR_MODE_FOCUS);

  char* adaptive_off[] = { "adaptive_color=off" };
  mask = parse_settings(&settings, 1, adaptive_off);
  assert(mask == BORDER_UPDATE_MASK_ADAPTIVE);
  assert(settings.adaptive_color == ADAPTIVE_COLOR_MODE_OFF);
  assert(!adaptive_color_mode_is_enabled(settings.adaptive_color));
  assert(!adaptive_color_mode_is_enabled((enum adaptive_color_mode)99));
  assert(adaptive_color_mode_transition_for(ADAPTIVE_COLOR_MODE_ACTIVE,
                                            (enum adaptive_color_mode)99)
         == ADAPTIVE_COLOR_TRANSITION_RESET);

  char* invalid_adaptive[] = { "adaptive_color=automatic" };
  assert(parse_settings(&settings, 1, invalid_adaptive) == 0);
  assert(settings.adaptive_color == ADAPTIVE_COLOR_MODE_OFF);

  char* adaptive_override[] = { "adaptive_color=active", "apply-to=42" };
  assert(parse_settings_contains_global_control(2, adaptive_override));
  assert(!parse_settings_scope_is_valid(2, adaptive_override));
  char* adaptive_focus_override[] = {
    "adaptive_color=focus", "apply-to=42"
  };
  assert(parse_settings_contains_global_control(2, adaptive_focus_override));
  assert(!parse_settings_scope_is_valid(2, adaptive_focus_override));
  assert(parse_settings_override(&local_override, 1, adaptive_active) == 0);
  assert(local_override.adaptive_color == ADAPTIVE_COLOR_MODE_OFF);
  assert(parse_settings_override(&local_override, 1, adaptive_focus) == 0);
  assert(local_override.adaptive_color == ADAPTIVE_COLOR_MODE_OFF);

  char* invalid_apply_target[] = { "apply-to=42trailing" };
  assert(parse_settings_apply_target(1, invalid_apply_target) == 0);
  assert(!parse_settings_scope_is_valid(1, invalid_apply_target));

  char* malformed_filter_override[] = {
    "blacklist=Ghostty", "apply-to=42trailing"
  };
  assert(!parse_settings_scope_is_valid(2, malformed_filter_override));
  char* malformed_active_only_override[] = {
    "active_only=on", "apply-to=42trailing"
  };
  assert(!parse_settings_scope_is_valid(2,
                                        malformed_active_only_override));
  char* zero_apply_target[] = { "width=7", "apply-to=0" };
  assert(!parse_settings_scope_is_valid(2, zero_apply_target));
  char* duplicate_apply_target[] = { "apply-to=41", "apply-to=42" };
  assert(!parse_settings_scope_is_valid(2, duplicate_apply_target));

  struct color_style original = {
    .stype = COLOR_STYLE_SOLID,
    .colors = { 0xff123456,
                0xff123456,
                0xff123456,
                0xff123456 }
  };
  settings.active_window = original;
  char* truncated_gradient[] = {
    "active_color=gradient(top_left=0xff000000,bottom_right=)"
  };
  assert(!(parse_settings(&settings, 1, truncated_gradient)
           & BORDER_UPDATE_MASK_ACTIVE));
  assert(settings.active_window.stype == original.stype);
  assert(memcmp(settings.active_window.colors,
                original.colors,
                sizeof(original.colors)) == 0);

  table_free(&g_blacklist);
  table_free(&g_whitelist);
}

static void test_cfnumber_arrays(void) {
  CFArrayRef empty = cfarray_of_cfnumbers(NULL,
                                          sizeof(uint64_t),
                                          0,
                                          kCFNumberSInt64Type);
  assert(empty);
  assert(CFArrayGetCount(empty) == 0);
  CFRelease(empty);

  uint32_t values[] = { 7, 42 };
  CFArrayRef array = cfarray_of_cfnumbers(values,
                                          sizeof(values[0]),
                                          2,
                                          kCFNumberSInt32Type);
  assert(array);
  assert(CFArrayGetCount(array) == 2);
  CFRelease(array);

  assert(!cfarray_of_cfnumbers(NULL,
                               sizeof(uint32_t),
                               1,
                               kCFNumberSInt32Type));
  assert(!cfarray_of_cfnumbers(values,
                               sizeof(uint32_t),
                               -1,
                               kCFNumberSInt32Type));
}

static void test_hashtable_fail_closed(void) {
  struct table table = { 0 };
  assert(!table_init(&table, 0, hash_string, compare_string));
  assert(!table_find(&table, "missing"));
  assert(table_init(&table, 2, hash_string, compare_string));
  assert(_table_add(&table, "one", 4, (void*)true));
  assert(_table_add(&table, "two", 4, (void*)true));
  assert(table_find(&table, "one"));
  assert(table_find(&table, "two"));
  struct bucket** buckets = table.buckets;
  int capacity = table.capacity;
  assert(table_clear(&table));
  assert(table.buckets == buckets);
  assert(table.capacity == capacity);
  assert(table.count == 0);
  assert(!table_find(&table, "one"));
  table_free(&table);
}

static void* drop_one_request(void* argument) {
  mach_port_t port = (mach_port_t)(uintptr_t)argument;
  union {
    struct mach_message message;
    uint8_t storage[sizeof(struct mach_message)
                    + sizeof(mach_msg_max_trailer_t)];
  } incoming = { 0 };
  assert(mach_msg(&incoming.message.header, MACH_RCV_MSG, 0,
                  sizeof(incoming), port, MACH_MSG_TIMEOUT_NONE,
                  MACH_PORT_NULL) == KERN_SUCCESS);
  mach_msg_destroy(&incoming.message.header);
  return NULL;
}

static bool mach_send_payload_for_test_drop(mach_port_t port, void* payload,
                                            uint32_t payload_size) {
  pthread_t thread;
  assert(pthread_create(&thread, NULL, drop_one_request,
                        (void*)(uintptr_t)port) == 0);
  char reply[64] = "unchanged";
  bool answered = mach_send_request(port, payload, payload_size, reply,
                                    sizeof(reply), 5000);
  pthread_join(thread, NULL);
  return !answered && reply[0] == '\0';
}

// A request travels with a send-once reply port; the server callback hands
// the handler a reply buffer and answers through that port.
void mach_message_callback(CFMachPortRef port, void* data, CFIndex size,
                           void* context);

static MACH_HANDLER(reply_test_handler) {
  assert(len > 0 && message);
  if (reply) snprintf(reply, reply_size, "answer");
}

static MACH_HANDLER(silent_test_handler) {
  (void)message;
  (void)len;
  assert(!reply && reply_size == 0);
}

static void* serve_one_request(void* argument) {
  mach_port_t port = (mach_port_t)(uintptr_t)argument;
  union {
    struct mach_message message;
    uint8_t storage[sizeof(struct mach_message)
                    + sizeof(mach_msg_max_trailer_t)];
  } incoming = { 0 };
  assert(mach_msg(&incoming.message.header, MACH_RCV_MSG, 0,
                  sizeof(incoming), port, MACH_MSG_TIMEOUT_NONE,
                  MACH_PORT_NULL) == KERN_SUCCESS);
  struct mach_server server = { .handler = reply_test_handler };
  mach_message_callback(NULL, &incoming, incoming.message.header.msgh_size,
                        &server);
  return NULL;
}

static void test_mach_request_reply(void) {
  mach_port_t task = mach_task_self();
  mach_port_t port = MACH_PORT_NULL;
  assert(mach_port_allocate(task, MACH_PORT_RIGHT_RECEIVE, &port)
         == KERN_SUCCESS);
  assert(mach_port_insert_right(task, port, port, MACH_MSG_TYPE_MAKE_SEND)
         == KERN_SUCCESS);

  char* request[] = { "status" };
  void* payload = NULL;
  uint32_t payload_size = 0;
  assert(mach_encode_arguments(1, request, &payload, &payload_size));

  pthread_t server_thread;
  assert(pthread_create(&server_thread, NULL, serve_one_request,
                        (void*)(uintptr_t)port) == 0);
  char reply[64];
  assert(mach_send_request(port, payload, payload_size, reply,
                           sizeof(reply), 2000));
  assert(strcmp(reply, "answer") == 0);
  pthread_join(server_thread, NULL);

  // A server that drops the request without answering (an older version)
  // destroys the reply right: the client returns at once, unanswered.
  assert(mach_send_payload_for_test_drop(port, payload, payload_size));

  // A plain message gets no reply buffer.
  assert(mach_send_message(port, payload, payload_size));
  union {
    struct mach_message message;
    uint8_t storage[sizeof(struct mach_message)
                    + sizeof(mach_msg_max_trailer_t)];
  } incoming = { 0 };
  assert(mach_msg(&incoming.message.header, MACH_RCV_MSG, 0,
                  sizeof(incoming), port, MACH_MSG_TIMEOUT_NONE,
                  MACH_PORT_NULL) == KERN_SUCCESS);
  struct mach_server server = { .handler = silent_test_handler };
  mach_message_callback(NULL, &incoming, incoming.message.header.msgh_size,
                        &server);

  free(payload);
  mach_dispose_port(task, &port);
}

int main(void) {
  test_argument_codec();
  test_outer_mach_validation();
  test_invalid_mach_message_cleanup();
  test_owned_mach_port_cleanup();
  test_mach_request_reply();
  test_filter_scope();
  test_cfnumber_arrays();
  test_hashtable_fail_closed();
  puts("safety tests passed");
  return 0;
}
