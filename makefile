FILES = src/main.c src/parse.c src/mach.c src/hashtable.c src/events.c src/windows.c src/border.c src/close_observer.c src/animation.c src/config_commands.c src/screen_capture.c src/adaptive_color.c src/edge_sampler.m src/space_bridge.m src/workspace_events.m src/appearance.m src/theme_picker.c src/file_watch.c src/app_rules.c
HEADERS = $(wildcard src/*.h src/misc/*.h)
LIBS = -framework AppKit -framework CoreVideo -framework ScreenCaptureKit -F/System/Library/PrivateFrameworks/ -framework SkyLight -lncurses
SAFETY_TEST_FILES = tests/safety_tests.c src/parse.c src/mach.c src/hashtable.c src/app_rules.c
SANITIZER_FLAGS = -fsanitize=address -fsanitize=undefined -fno-omit-frame-pointer
THREAD_SANITIZER_FLAGS = -fsanitize=thread -fno-omit-frame-pointer
DEPLOYMENT_FLAGS = -mmacosx-version-min=14.0
# Extra compiler flags, e.g. make EXTRA_CFLAGS=-DADAPTIVE_COLOR_ENABLED=1
EXTRA_CFLAGS ?=

all: bin/borders

bin/borders: $(FILES) $(HEADERS) makefile | bin
	clang -std=c99 $(DEPLOYMENT_FLAGS) $(EXTRA_CFLAGS) -O3 -g $(FILES) -o bin/borders $(LIBS)

debug: | bin
	clang -std=c99 $(DEPLOYMENT_FLAGS) $(EXTRA_CFLAGS) -O0 -g -DDEBUG $(FILES) -o bin/debug $(LIBS)

warnings: | bin
	clang -std=c99 $(DEPLOYMENT_FLAGS) $(EXTRA_CFLAGS) -Wall -Wextra -Werror -O0 -g $(FILES) -o bin/warnings-check $(LIBS)

asan: | bin
	clang -std=c99 $(DEPLOYMENT_FLAGS) $(EXTRA_CFLAGS) -Wall -g -fsanitize=address -fsanitize=undefined -fno-omit-frame-pointer -g $(FILES) -o bin/debug $(LIBS)
	./bin/debug

test: | bin
	clang -std=c99 -Wall -Wextra -O0 -g -Isrc -DADAPTIVE_COLOR_ENABLED=1 $(SAFETY_TEST_FILES) -o bin/safety_tests $(LIBS)
	./bin/safety_tests
	clang -std=c99 -Wall -Wextra -Werror -O0 -g -Isrc tests/adaptive_disabled_test.c src/parse.c src/mach.c src/hashtable.c -o bin/adaptive_disabled_test $(LIBS)
	./bin/adaptive_disabled_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/config_file_test.c -o bin/config_file_test
	./bin/config_file_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/config_convert_test.c -o bin/config_convert_test
	./bin/config_convert_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/theme_list_test.c -o bin/theme_list_test
	./bin/theme_list_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/file_watch_test.c src/file_watch.c -framework CoreFoundation -o bin/file_watch_test
	./bin/file_watch_test
	clang -std=c99 -Wall -Wextra -O0 -g -ffunction-sections tests/color_style_test.c src/hashtable.c -Wl,-dead_strip $(LIBS) -o bin/color_style_test
	./bin/color_style_test
	clang -std=c99 -Wall -Wextra -O0 -g tests/config_path_test.c -o bin/config_path_test
	./bin/config_path_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/test_active_only.c -o bin/test_active_only
	./bin/test_active_only
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/window_policy_test.c -o bin/window_policy_test
	./bin/window_policy_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/geometry_test.c -o bin/geometry_test -framework CoreGraphics
	./bin/geometry_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/space_recovery_test.c -o bin/space_recovery_test
	./bin/space_recovery_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/focus_recovery_test.c -o bin/focus_recovery_test
	./bin/focus_recovery_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/animation_lifecycle_test.c -o bin/animation_lifecycle_test -framework CoreVideo
	./bin/animation_lifecycle_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/adaptive_color_test.c src/adaptive_color.c -o bin/adaptive_color_test
	./bin/adaptive_color_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/adaptive_lifecycle_test.c -o bin/adaptive_lifecycle_test
	./bin/adaptive_lifecycle_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/mission_control_test.c -o bin/mission_control_test
	./bin/mission_control_test
	clang -std=c99 -Wall -Wextra -Werror -O0 -g tests/service_restart_test.c -o bin/service_restart_test
	./bin/service_restart_test

test-sanitize: | bin
	clang -std=c99 -Wall -Wextra -O1 -g $(SANITIZER_FLAGS) -Isrc -DADAPTIVE_COLOR_ENABLED=1 $(SAFETY_TEST_FILES) -o bin/safety_tests_sanitize $(LIBS)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/safety_tests_sanitize
	clang -std=c99 -Wall -Wextra -O1 -g $(SANITIZER_FLAGS) tests/color_style_test.c src/hashtable.c -o bin/color_style_test_sanitize $(LIBS)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/color_style_test_sanitize
	clang -std=c99 -Wall -Wextra -O1 -g $(SANITIZER_FLAGS) tests/config_path_test.c -o bin/config_path_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/config_path_test_sanitize
	clang -std=c99 -Wall -Wextra -O1 -g $(SANITIZER_FLAGS) tests/config_file_test.c -o bin/config_file_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/config_file_test_sanitize
	clang -std=c99 -Wall -Wextra -O1 -g $(SANITIZER_FLAGS) tests/config_convert_test.c -o bin/config_convert_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/config_convert_test_sanitize
	clang -std=c99 -Wall -Wextra -O1 -g $(SANITIZER_FLAGS) tests/theme_list_test.c -o bin/theme_list_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/theme_list_test_sanitize
	clang -std=c99 -Wall -Wextra -O1 -g $(SANITIZER_FLAGS) tests/file_watch_test.c src/file_watch.c -framework CoreFoundation -o bin/file_watch_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/file_watch_test_sanitize
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(SANITIZER_FLAGS) tests/test_active_only.c -o bin/test_active_only_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/test_active_only_sanitize
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(SANITIZER_FLAGS) tests/window_policy_test.c -o bin/window_policy_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/window_policy_test_sanitize
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(SANITIZER_FLAGS) tests/geometry_test.c -o bin/geometry_test_sanitize -framework CoreGraphics
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/geometry_test_sanitize
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(SANITIZER_FLAGS) tests/space_recovery_test.c -o bin/space_recovery_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/space_recovery_test_sanitize
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(SANITIZER_FLAGS) tests/focus_recovery_test.c -o bin/focus_recovery_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/focus_recovery_test_sanitize
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(SANITIZER_FLAGS) tests/animation_lifecycle_test.c -o bin/animation_lifecycle_test_sanitize -framework CoreVideo
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/animation_lifecycle_test_sanitize
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(SANITIZER_FLAGS) tests/adaptive_color_test.c src/adaptive_color.c -o bin/adaptive_color_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/adaptive_color_test_sanitize
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(SANITIZER_FLAGS) tests/adaptive_lifecycle_test.c -o bin/adaptive_lifecycle_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/adaptive_lifecycle_test_sanitize
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(SANITIZER_FLAGS) tests/mission_control_test.c -o bin/mission_control_test_sanitize
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./bin/mission_control_test_sanitize

test-thread: | bin
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(THREAD_SANITIZER_FLAGS) tests/animation_lifecycle_test.c -o bin/animation_lifecycle_test_tsan -framework CoreVideo
	TSAN_OPTIONS=halt_on_error=1 ./bin/animation_lifecycle_test_tsan
	clang -std=c99 -Wall -Wextra -Werror -O1 -g $(THREAD_SANITIZER_FLAGS) tests/adaptive_lifecycle_test.c -o bin/adaptive_lifecycle_test_tsan
	TSAN_OPTIONS=halt_on_error=1 ./bin/adaptive_lifecycle_test_tsan

# The man page is written in docs/borders.1.scd (scdoc). make docs renders
# it as roff for man and as Markdown for reading on GitHub; commit both.
# Needs scdoc and pandoc (brew install scdoc pandoc).
docs: docs/borders.1 docs/borders.md

docs/borders.1: docs/borders.1.scd
	scdoc < $< > $@.tmp && mv $@.tmp $@

docs/borders.md: docs/borders.1
	{ echo '<!-- Generated from docs/borders.1.scd by "make docs"; do not edit. -->'; \
	  echo; \
	  pandoc -f man -t gfm $<; } > $@.tmp && mv $@.tmp $@

bin:
	mkdir bin

clean:
	rm -rf bin

.PHONY: all docs debug warnings asan test test-sanitize test-thread clean
