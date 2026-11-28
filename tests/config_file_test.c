// Tests the configuration file format: telling scripts from option lists and
// splitting option lists into lines.
#include <assert.h>
#include <stdio.h>
#include <string.h>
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

int main(void) {
  test_script_detection();
  test_split();
  puts("config file tests passed");
  return 0;
}
