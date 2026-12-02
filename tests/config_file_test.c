// Tests the configuration file format: telling scripts from option lists and
// splitting option lists into lines.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../src/config_file.h"

static void test_script_detection(void) {
  // Shebang
  assert(config_text_is_script("#!/bin/bash\nwidth=6.0\n"));
  // Upstream style without shebang (the old default bordersrc)
  assert(config_text_is_script("options=(\n\tstyle=round\n)\n"
                               "borders \"${options[@]}\"\n"));
  assert(config_text_is_script("exec borders width=5\n"));
  assert(config_text_is_script("borders\n"));

  // Option lists
  assert(!config_text_is_script("style=round\nwidth=6.0\n"));
  assert(!config_text_is_script("# borders theme\nwidth=6.0\n"));
  assert(!config_text_is_script("blacklist=borders,Safari\n"));
  assert(!config_text_is_script("whitelist=/Applications/my-borders\n"));
  assert(!config_text_is_script(""));
}

static void test_split(void) {
  char text[] =
      "# neon\n"
      "\n"
      "style=round\n"
      "  width=12.0  \n"
      "\t# indented comment\n"
      "blacklist=\"Leader Key,CleanShot\"\r\n"
      "active_color=glow(0xff00ffd5)";
  struct config_line lines[8];
  int count = config_text_split(text, lines, 8);
  assert(count == 4);
  assert(strcmp(lines[0].text, "style=round") == 0);
  assert(lines[0].line_number == 3);
  assert(strcmp(lines[1].text, "width=12.0") == 0);
  assert(lines[1].line_number == 4);
  assert(strcmp(lines[2].text, "blacklist=Leader Key,CleanShot") == 0);
  assert(lines[2].line_number == 6);
  assert(strcmp(lines[3].text, "active_color=glow(0xff00ffd5)") == 0);
  assert(lines[3].line_number == 7);

  // An empty quoted value keeps the key.
  char empty_value[] = "blacklist=\"\"\n";
  assert(config_text_split(empty_value, lines, 8) == 1);
  assert(strcmp(lines[0].text, "blacklist=") == 0);

  // The line limit is respected.
  char many[] = "a=1\nb=2\nc=3\n";
  assert(config_text_split(many, lines, 2) == 2);
}

static void test_theme_reference(void) {
  char path[64];
  assert(!config_theme_reference_is_valid("/tmp/two\nlines"));
  assert(config_theme_reference_path("neon", "/themes", path, sizeof(path)));
  assert(strcmp(path, "/themes/neon") == 0);
  assert(config_theme_reference_path("/tmp/x.conf", "/themes", path,
                                     sizeof(path)));
  assert(strcmp(path, "/tmp/x.conf") == 0);

  // Names must stay inside the themes folder.
  assert(!config_theme_reference_is_valid(""));
  assert(!config_theme_reference_is_valid("../bordersrc"));
  assert(config_theme_reference_is_valid("sub/theme"));  // subfolders
  assert(!config_theme_reference_is_valid(".hidden"));
  assert(config_theme_reference_path("a/b", "/themes", path, sizeof(path)));
  assert(strcmp(path, "/themes/a/b") == 0);
  assert(!config_theme_reference_path("a/../b", "/themes", path, sizeof(path)));

  // Too long for the buffer
  char small[8];
  assert(!config_theme_reference_path("neon", "/themes", small,
                                      sizeof(small)));
}

static void test_settings_values(void) {
  char value[64];
  const char* settings = "# borders settings\n"
                         "theme=neon\n"
                         "  theme = ignored-with-blank\n"
                         "other=1\n";
  assert(config_text_get_value(settings, "theme", value, sizeof(value)));
  assert(strcmp(value, "neon") == 0);
  assert(!config_text_get_value(settings, "missing", value, sizeof(value)));
  assert(config_text_get_value("theme=\"/tmp/my theme\"\n", "theme", value,
                               sizeof(value)));
  assert(strcmp(value, "/tmp/my theme") == 0);
  assert(!config_text_get_value("theme=\n", "theme", value, sizeof(value)));

  // Replace the value, keep comments and other keys.
  char* updated = config_text_set_value("# mine\ntheme=neon\nother=1\n",
                                        "theme", "dracula");
  assert(strcmp(updated, "# mine\ntheme=dracula\nother=1\n") == 0);
  free(updated);

  // Append when missing, also to a text without a final newline.
  updated = config_text_set_value("other=1", "theme", "neon");
  assert(strcmp(updated, "other=1\ntheme=neon\n") == 0);
  free(updated);
  updated = config_text_set_value(NULL, "theme", "neon");
  assert(strcmp(updated, "theme=neon\n") == 0);
  free(updated);

  // Remove, including duplicates; a longer value than before fits.
  updated = config_text_set_value("theme=a\nx=1\ntheme=b\n", "theme", NULL);
  assert(strcmp(updated, "x=1\n") == 0);
  free(updated);
  updated = config_text_set_value("theme=a\n", "theme",
                                  "/a/much/longer/absolute/path/to/a/theme");
  assert(strcmp(updated, "theme=/a/much/longer/absolute/path/to/a/theme\n")
         == 0);
  free(updated);

  assert(config_setting_key_is_known("file_import", 11));
  assert(config_setting_key_is_known("flash_color", 11));
  assert(config_setting_key_is_known("flash_count", 11));
  assert(config_setting_key_is_known("flash_blink_ms", 14));
  enum config_file_import mode = CONFIG_FILE_IMPORT_KEEP;
  assert(config_file_import_parse("move", &mode));
  assert(mode == CONFIG_FILE_IMPORT_MOVE);
  assert(config_file_import_parse("copy", &mode));
  assert(mode == CONFIG_FILE_IMPORT_COPY);
  assert(config_file_import_parse("keep", &mode));
  assert(mode == CONFIG_FILE_IMPORT_KEEP);
  assert(!config_file_import_parse("Move", &mode));
  assert(!config_file_import_parse("", &mode));
  assert(mode == CONFIG_FILE_IMPORT_KEEP);

  assert(config_setting_key_is_known("theme", 5));
  assert(!config_setting_key_is_known("themes", 6));
  assert(!config_setting_key_is_known("them", 4));
}

static void test_command_detection(void) {
  assert(config_text_calls_borders("borders width=3\n"));
  assert(config_text_calls_borders("  exec borders width=3 &\n"));
  assert(config_text_calls_borders("/opt/homebrew/bin/borders width=3\n"));
  assert(config_text_calls_borders("set -e; borders width=3\n"));
  assert(config_text_calls_borders("true && borders width=3\n"));
  // Values and paths in options are not commands.
  assert(!config_text_calls_borders("blacklist=Finder,borders\n"));
  assert(!config_text_calls_borders("whitelist=\"Terminal,borders\"\n"));
  assert(!config_text_calls_borders("whitelist=/Applications/borders\n"));
  assert(!config_text_calls_borders("width=5 # borders\n"));
  assert(!config_text_calls_borders("my-borders width=3\n"));

  bool truncated = false;
  char lines_text[] = "a=1\nb=2\n# comment\n\n";
  struct config_line lines[4];
  assert(config_text_split_checked(lines_text, lines, 2, &truncated) == 2);
  assert(!truncated);
  char more_text[] = "a=1\nb=2\nc=3\n";
  assert(config_text_split_checked(more_text, lines, 2, &truncated) == 2);
  assert(truncated);
}

static void test_reading_and_scripts(void) {
  // A script must call borders to be usable; a shebang alone is not enough.
  assert(config_text_is_script("#!/bin/sh\necho hello\n"));
  assert(!config_text_calls_borders("#!/bin/sh\necho hello\n"));
  assert(config_text_calls_borders("#!/bin/sh\nborders width=3\n"));
  assert(!config_text_calls_borders("# borders\nwidth=3\n"));

  char path[] = "/tmp/config_file_test.XXXXXX";
  int descriptor = mkstemp(path);
  assert(descriptor >= 0);
  const char binary[] = { 'w', '=', '1', '\0', 'x' };
  assert(write(descriptor, binary, sizeof(binary)) == (ssize_t)sizeof(binary));
  close(descriptor);

  enum config_read_status status = CONFIG_READ_OK;
  assert(!config_file_read(path, &status));
  assert(status == CONFIG_READ_BINARY);

  FILE* file = fopen(path, "w");
  assert(file && fputs("width=3\n", file) >= 0 && fclose(file) == 0);
  char* content = config_file_read(path, &status);
  assert(content && status == CONFIG_READ_OK);
  assert(strcmp(content, "width=3\n") == 0);
  free(content);
  unlink(path);

  assert(!config_file_read("/nonexistent/config", &status));
  assert(status == CONFIG_READ_FAILED);
}

static void test_sections(void) {
  char text[] =
      "style=round\n"
      "[dark]\n"
      "active_color=0xff89b4fa\n"
      "[light]\n"
      "active_color=0xff1e66f5\n"
      "[evening]\n"
      "width=9\n"
      "[dark]\n"
      "width=4\n";
  struct config_line lines[16];
  int count = config_text_split(text, lines, 16);
  assert(count == 6);
  assert(strcmp(lines[0].text, "style=round") == 0);
  assert(lines[0].section == CONFIG_SECTION_NONE);
  assert(lines[1].section == CONFIG_SECTION_DARK);
  assert(lines[1].line_number == 3);
  assert(lines[2].section == CONFIG_SECTION_LIGHT);
  assert(strcmp(lines[3].text, "[evening]") == 0);
  assert(lines[3].section == CONFIG_SECTION_UNKNOWN_HEADER);
  assert(lines[4].section == CONFIG_SECTION_UNKNOWN);
  assert(strcmp(lines[5].text, "width=4") == 0);
  assert(lines[5].section == CONFIG_SECTION_DARK);
}

static void test_app_sections(void) {
  char text[] =
      "width=6\n"
      "[app Terminal, iTerm2]\n"
      "active_color=0xffff0000\n"
      "[dark]\n"
      "width=4\n"
      "[app ]\n"
      "width=9\n";
  struct config_line lines[8];
  int count = config_text_split(text, lines, 8);
  assert(count == 5);
  assert(lines[1].section == CONFIG_SECTION_APP);
  assert(strcmp(lines[1].section_names, "Terminal, iTerm2") == 0);
  assert(lines[2].section == CONFIG_SECTION_DARK);
  assert(lines[2].section_names == NULL);
  // "[app ]" without a name is an unknown section
  assert(lines[3].section == CONFIG_SECTION_UNKNOWN_HEADER);
  assert(lines[4].section == CONFIG_SECTION_UNKNOWN);
}

int main(void) {
  test_app_sections();
  test_command_detection();
  test_sections();
  test_reading_and_scripts();
  test_settings_values();
  test_script_detection();
  test_split();
  test_theme_reference();
  puts("config file tests passed");
  return 0;
}
