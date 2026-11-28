// Tests the conversion of upstream configuration scripts into option lists,
// using real configurations from public dotfiles.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/config_convert.h"

// Converts script and checks that the option lines (everything after the
// header and comments) are exactly expected.
static void expect_options(const char* script, const char* expected) {
  char error[256] = { 0 };
  char* converted = config_convert_script(script, "test", error,
                                          sizeof(error));
  if (!converted) {
    fprintf(stderr, "conversion failed: %s\n", error);
    assert(converted);
  }
  // The option lines follow the first empty line.
  const char* options = strstr(converted, "\n\n");
  assert(options);
  options += 2;
  if (strcmp(options, expected) != 0) {
    fprintf(stderr, "got:\n%s\nexpected:\n%s\n", options, expected);
    assert(0);
  }
  free(converted);
}

static void expect_failure(const char* script, const char* reason_part) {
  char error[256] = { 0 };
  char* converted = config_convert_script(script, "test", error,
                                          sizeof(error));
  assert(!converted);
  if (!strstr(error, reason_part)) {
    fprintf(stderr, "error '%s' does not contain '%s'\n", error,
            reason_part);
    assert(0);
  }
}

int main(void) {
  // FelixKratz: the upstream array style
  expect_options("#!/bin/bash\n"
                 "\n"
                 "options=(\n"
                 "\tstyle=round\n"
                 "\twidth=6.0\n"
                 "\thidpi=off\n"
                 "\tactive_color=0xc0e2e2e3\n"
                 ")\n"
                 "\n"
                 "borders \"${options[@]}\"\n",
                 "style=round\nwidth=6.0\nhidpi=off\nactive_color=0xc0e2e2e3\n");

  // The old default bordersrc without a shebang
  expect_options("options=(\n\tstyle=round\n\twidth=6.0\n)\n\n\n"
                 "borders \"${options[@]}\"\n",
                 "style=round\nwidth=6.0\n");

  // TechDufus: quoted glow/gradient values and commented-out lines
  expect_options("#!/usr/bin/env bash\n"
                 "options=(\n"
                 "  style=round\n"
                 "  active_color=\"glow(0xff74c7ec)\" # Sapphire\n"
                 "  # active_color=\"gradient(top_left=0xfff5c2e7,"
                 "bottom_right=0xff89dceb)\"\n"
                 "  hidpi=on  # retina\n"
                 "  blacklist=\"Finder,Preview\"\n"
                 ")\n"
                 "borders \"${options[@]}\"\n",
                 "style=round\nactive_color=glow(0xff74c7ec)\nhidpi=on\n"
                 "blacklist=Finder,Preview\n");

  // drmohundro: line continuations and a trailing &
  expect_options("#!/bin/bash\n"
                 "borders \\\n"
                 "  active_color=0xffcba6f7 \\\n"
                 "  width=5 \\\n"
                 "  style=round &\n",
                 "active_color=0xffcba6f7\nwidth=5\nstyle=round\n");

  // Cu3PO42: one line, no shebang; also "exec" and single quotes
  expect_options("borders active_color=0xffb7bdf8 width=5.0\n",
                 "active_color=0xffb7bdf8\nwidth=5.0\n");
  expect_options("set -e\nexec borders 'blacklist=Leader Key,CleanShot'\n",
                 "blacklist=Leader Key,CleanShot\n");

  // borders called by its path
  expect_options("#!/bin/bash\n/opt/homebrew/bin/borders width=5.0 &\n",
                 "width=5.0\n");
  expect_options("/usr/local/bin/borders active_color=0xffe1e3e4\n",
                 "active_color=0xffe1e3e4\n");

  // Comments are kept in the header.
  char error[256];
  char* converted = config_convert_script("#!/bin/bash\n# Nord theme\n"
                                          "borders width=3\n", "nord", error,
                                          sizeof(error));
  assert(converted);
  assert(strcmp(converted, "# Converted from the script nord by borders\n"
                           "# Nord theme\n\nwidth=3\n") == 0);
  free(converted);

  // Scripts that need a shell
  expect_failure("source \"$HOME/.config/sketchybar/colors.sh\"\n"
                 "borders active_color=$BORDER_ACTIVE_COLOR\n",
                 "line 1");
  expect_failure("borders width=5 active_color=$COLOR\n",
                 "shell variable");
  expect_failure("if [ \"$(defaults read -g AppleInterfaceStyle)\" ]; then\n"
                 "  borders width=5\nfi\n",
                 "line 1");
  expect_failure("echo hello\n", "cannot be converted");
  expect_failure("#!/bin/sh\n# nothing here\n", "does not call borders");
  expect_failure("borders width=5 | tee log\n", "pipes");
  expect_failure("borders 'width=5\n", "unterminated quote");

  puts("config convert tests passed");
  return 0;
}
