# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

This is a fork of [FelixKratz/JankyBorders](https://github.com/FelixKratz/JankyBorders),
based on its version 1.9.0 and the work of
[qeesung/JankyBorders](https://github.com/qeesung/JankyBorders). Earlier versions are
listed in the upstream project.

## [Unreleased]

### Fixed

- Clicking the Desktop, from another application or from a Finder window,
  left the topmost Finder window with the border of the focused window, and
  with `order=above` that border covered other applications' windows in
  front of it. With the Accessibility permission, borders now sees that
  Finder's focus is on the Desktop and shows no focused border.

## [2.4.1] - 2026-12-24

### Changed

- `borders status` explains how to switch on a missing Accessibility
  permission, and README and man page say that macOS 27.3 asks without a
  dialog: borders appears under `+` › *Recently Requested* in *System & App
  Protection Override*.

### Fixed

- Some windows kept their borders in native fullscreen with `order=above`,
  while others didn't. Borders in fullscreen are now always hidden. Windows
  in Split View keep theirs.
- A window that leaves native fullscreen could sometimes get square borders
  even when another style was selected. The corner radius is now read again
  on every update.

## [2.4.0] - 2026-12-21

### Added

- `borders status` asks the running service for its version, its program
  file and whether it has the Accessibility permission, and prints the
  answer. macOS grants permissions per program file, so a check in the
  terminal could only report the terminal's.

### Removed

- `borders --screen-capture-status` and `borders --request-screen-capture`
  exist only in builds with `adaptive_color`, the only feature that needs
  the screen-recording permission. They reported and requested the
  permission of the terminal, not of the borders service; they now say so.

### Fixed

- The service's log no longer suggests `--request-screen-capture` for a
  missing screen-recording permission.
- The man page and README name the list for the accessibility permission on
  macOS 27.3: *System & App Protection Override*.

## [2.3.4] - 2026-12-21

### Fixed

- Moving the focused window onto another display no longer leaves its border
  behind on the old display; the border follows the window once macOS has
  moved it to the new display.

## [2.3.3] - 2026-12-15

### Fixed

- The border of a Finder window closed with its close button (the red one)
  now also disappears when the window starts to zoom into its folder icon;
  2.3.2 only handled windows closed with the keyboard.

## [2.3.2] - 2026-12-15

### Fixed

- Finder windows that zoom from their folder icon when they open, or back
  into it when they close (e.g. a folder on the desktop), no longer show their
  border at full size during that animation. Hiding it at the start of the
  close animation needs the Accessibility permission.

## [2.3.1] - 2026-12-06

### Fixed

- Minimizing a window hides its border as soon as the window starts to shrink
  into the Dock, instead of after the animation; restoring it from the Dock
  shows the border only once the window is back in place.

## [2.3.0] - 2026-12-04

### Added

- The service asks for the Accessibility permission at start-up while it is
  missing, once per program file (that is, once after each update). macOS
  ties the permission to the program file, so every update lost it without
  notice. Once granted, it is used at once, without a restart, and the log
  says whether the service has it. `a11y_prompt=off` in the config file
  never asks; `a11y_asked` there records the program it asked for.
- `a11y=on|off` in the config file switches the use of the accessibility API
  (finding the focused window, hiding the border of a closing window); on by
  default.
- The man page is also available as [docs/borders.md](docs/borders.md), for
  reading on GitHub; `make docs` renders both forms from the scdoc source.

### Changed

- `blacklist` and `whitelist` move from the themes to the config file,
  where a change applies at once; on the command line and in themes they
  are ignored with a message. Which applications get a border is not part
  of the appearance, and switching themes reset the lists.
- `ax_focus` is replaced by `a11y` in the config file and ignored with a
  message, on the command line and in themes. It is not part of the
  appearance, and switching themes reset it. `a11y=off` also stops hiding
  the border of a closing window early, which `ax_focus` did not cover.

### Fixed

- The man page sends bug reports to this fork's issue tracker instead of
  upstream's, and the README no longer links to the upstream wiki.
- README and man page no longer claim that borders never uses the
  accessibility API.

## [2.2.0] - 2026-12-02

### Added

- A running border service replaces itself with the updated program as soon as a newer
  `borders` command reaches it, e.g. after `brew upgrade` when borders was started from a
  `yabairc`; it then applies the theme (or its startup options) and the command. The
  Homebrew formula also restarts the `jankyborders` service after an upgrade.
- Built-in themes: the example themes installed with borders are listed by `borders theme`
  below your own ones, with the folder they are installed in, and can be selected without
  copying them as `builtin/<name>`, e.g. `borders theme builtin/hacker/gibson`; they never
  clash with your own themes. `builtin_themes=off` in the config file hides them.
- The README shows a theme file with every option at its default value and the config
  file with all settings.

## [2.1.0] - 2026-12-02

### Added

- The Homebrew formula installs the example themes; copy them with
  `cp -R $(brew --prefix jankyborders)/share/jankyborders/themes/* ~/.config/borders/themes/`.
- `-f` as short form of `--file`, e.g. `borders -f ~/x.conf`.
- `borders flash` lets the focused border blink, e.g. `make && borders flash`;
  `borders flash=<color>` uses another colour once. `flash_color`, `flash_count` and
  `flash_blink_ms` in the config file set the defaults (white, 3 blinks of 300 ms).
- Rules per application: lines after `[app <name>, ...]` in a theme (or
  `app:<name>:<option>` on the command line) only apply to the windows of those
  applications, on top of the settings for all windows and the current mode.
- Live reload: while borders runs, the active theme is applied again as soon as its file
  is saved (also when an editor saves by replacing the file).
- Interactive theme list: in a terminal, `borders theme` shows the themes as a list to
  move through with the arrow keys, with a live preview of the selected theme; Enter
  keeps it, Esc restores the previous one. `--no-preview` or `theme_preview=off` turn the
  preview off.
- Theme subfolders: a theme in `themes/hacker/gibson` is called `hacker/gibson`, and the
  list groups themes by folder. The example themes are sorted into `hacker/`,
  `matrix/` and `retro/`.
- Gradients with up to eight colours (`gradient(top=A,B,C,bottom=D)`) and at any angle
  (`gradient(angle=135,A,B,C)`, as in CSS). The glow of a gradient uses the mean of all
  its colours.
- A `square` example theme; all other example themes use round borders, which suit the
  strongly rounded windows of macOS 26 and later.
- Example themes using them: `retro/synthwave`, `retro/vaporwave`, `retro/outrun`,
  `nature/aurora`, `nature/sunset`, `nature/fire` and `colors/rainbow`;
  `matrix/matrix-rain` got a third colour.
- Vertical and horizontal gradients: `gradient(top=...,bottom=...)` and
  `gradient(left=...,right=...)`, also inside `glow(...)`.
- Example themes in the `themes` folder, inspired by Hackers and The Matrix:
  `hacker/acid-burn`, `hacker/crash-override`, `hacker/gibson`, `hacker/hack-the-planet`,
  `matrix/matrix`, `matrix/matrix-rain`, `matrix/red-pill`, `retro/amber-crt`, plus `neon`.

### Fixed

- The border of a closing window disappears at once instead of about 0.3 s later on
  macOS 27 (needs the accessibility permission, as for `ax_focus=on`).
- Window screenshots (Shift-Command-4, then Space) capture the window again instead of
  only its border; this happened with `order=above` anywhere in the window and with
  `order=below` near its edge. Border windows are now shaped as a ring around their
  window.
- Square windows (a corner radius of 0) get a square border again instead of one with
  9 pt rounded corners.
- `position=auto` at a screen edge: every edge shows the same width; edges at the top or
  bottom of the screen were moved on the wrong side, and the other edges were 1 pt wider.

### Changed

- `borders theme` replaces `borders --theme`, like other commands such as `flash` and
  `reset`; `--theme` keeps working as the old spelling.

## [2.0.0] - 2026-11-28

### Added

- Themes: configuration files in `~/.config/borders/themes`. `borders --theme` lists them,
  `borders --theme <name>` applies one at once and uses it again at the next start.
- `borders --file <path>` applies any configuration file; with `--keep`, `--copy` or
  `--move` (or `file_import=` in the config file) a file outside the themes folder stays
  where it is, is copied or is moved into the themes folder. borders always prints what it
  did.
- A new configuration format: one option per line, `#` comments, quoted values. borders
  reads it itself and reports invalid lines with file name and line number.
- `[dark]` and `[light]` sections in themes (`dark:<option>`/`light:<option>` on the
  command line): colours and other appearance options follow the macOS appearance and
  switch immediately.
- `~/.config/borders/config` for the settings of borders itself (`theme=`,
  `file_import=`).
- `reset` returns to the default settings before the following options are applied.
- `corner_fill=on` fills the gaps between rounded window corners and a square border, so
  the window itself looks square.
- `position=auto|inside|center|outside|legacy` places the border relative to the window
  edge; `legacy` draws exactly like upstream.
- `style=none` hides all borders without stopping borders.
- `active_only=on` draws a border only around the focused window.
- Per-edge colours (`active_color=top,right,bottom,left`) and glow combined with a
  gradient, e.g. `glow(gradient(top_left=...,bottom_right=...))`.
- `$XDG_CONFIG_HOME/borders` is used when `XDG_CONFIG_HOME` is set.

### Changed

- **BREAKING:** Configuration scripts are no longer run. Scripts in the upstream format
  are converted into option lists instead (`--theme`/`--file` keep the original as
  `.bak`); scripts that need a shell (variables, `if`, `$(...)`) have to be rewritten.
- **BREAKING:** `position=center` is the default; with the default `order=below` it
  looks like upstream.
- **BREAKING:** `adaptive_color` is disabled: after a screen capture, macOS stops honouring
  the stacking order of the borders, so they ended up behind other windows. `active` and
  `focus` are rejected with a message; build with
  `make EXTRA_CFLAGS=-DADAPTIVE_COLOR_ENABLED=1` to try it anyway.
- Invalid options are reported and skipped; the valid options of the same call or file
  still apply. Warnings appear immediately, also when the output goes to a file or pipe.
- Switching themes no longer recreates the borders unless a setting needs it, so it does
  not flicker.

### Deprecated

- `bordersrc` is only used, with a warning, when no theme is set. Move it into the themes
  folder and select it with `borders --theme <name>`.

### Removed

- **BREAKING:** The service installer of the qeesung fork (`make install-service` and the
  other service and signing targets). Build with `make` and start borders as before.

### Fixed

- Borders stay visible after leaving native fullscreen and after moving windows between
  Spaces.
- Borders are hidden while Mission Control is shown on macOS 27.
- Document windows of some apps get a border again, and transient overlays no longer get
  one.
- `ax_focus=on` without the accessibility permission no longer ends borders; it falls
  back to the window server. A hanging frontmost app no longer blocks borders.
- borders no longer crashes at start-up when a private SkyLight function is missing.
- Borders of closed windows on Spaces with large ids are removed.
- `order=a` and `order=b` from upstream configurations work again.
- A closed output pipe (e.g. `borders | grep ...`) no longer ends borders.
- Malformed commands from other processes are rejected instead of corrupting the
  settings.

[unreleased]: https://github.com/Metal-Snake/JankyBorders/compare/v2.4.1...HEAD
[2.4.1]: https://github.com/Metal-Snake/JankyBorders/compare/v2.4.0...v2.4.1
[2.4.0]: https://github.com/Metal-Snake/JankyBorders/compare/v2.3.4...v2.4.0
[2.3.4]: https://github.com/Metal-Snake/JankyBorders/compare/v2.3.3...v2.3.4
[2.3.3]: https://github.com/Metal-Snake/JankyBorders/compare/v2.3.2...v2.3.3
[2.3.2]: https://github.com/Metal-Snake/JankyBorders/compare/v2.3.1...v2.3.2
[2.3.1]: https://github.com/Metal-Snake/JankyBorders/compare/v2.3.0...v2.3.1
[2.3.0]: https://github.com/Metal-Snake/JankyBorders/compare/v2.2.0...v2.3.0
[2.2.0]: https://github.com/Metal-Snake/JankyBorders/compare/v2.1.0...v2.2.0
[2.1.0]: https://github.com/Metal-Snake/JankyBorders/compare/v2.0.0...v2.1.0
[2.0.0]: https://github.com/Metal-Snake/JankyBorders/compare/v1.9.0...v2.0.0
