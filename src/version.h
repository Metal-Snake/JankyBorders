#pragma once

#define MAJOR 2
#define MINOR 3
#define PATCH 1

#define BORDERS_VERSION_TEXT(value) #value
#define BORDERS_VERSION_STRING(major, minor, patch) \
  BORDERS_VERSION_TEXT(major) "." BORDERS_VERSION_TEXT(minor) "." \
  BORDERS_VERSION_TEXT(patch)
// "2.1.0"
#define BORDERS_VERSION BORDERS_VERSION_STRING(MAJOR, MINOR, PATCH)
// What borders --version prints: "borders-v2.1.0"
#define BORDERS_VERSION_OUTPUT "borders-v" BORDERS_VERSION
