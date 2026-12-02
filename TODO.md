# TODO

## Features

- [ ] **Reload the active theme live**: watch the active theme file and apply it again
  when it is saved, so colours can be tuned without `borders --theme` each time.
- [ ] **Rules per application**: sections such as `[app Terminal]` in a theme, applied to
  the windows of that application (same pattern as `[dark]`/`[light]`).
- [ ] **`borders flash`**: let the active border light up briefly, for scripts such as
  `make && borders flash`.
- [ ] **Focus transition**: fade the border in/out (window alpha, no redraw) or blend the
  colour over ~200 ms when the focus changes; an option such as
  `focus_animation=fade|color|off` with a duration.
- [ ] **Gradients with more than two colours**: e.g. `gradient(top=...,middle=...,bottom=...)`
  or a free angle, for rainbow/synthwave looks.
- [ ] **Colour per Space**: each Space gets its own border colour, so it is clear which
  Space is shown.
- [ ] **Colour by macOS Focus mode**: e.g. another border while Do Not Disturb is on;
  first check how reliably the mode can be read.
- [ ] **Interactive theme picker**: in a terminal, `borders --theme` without a name shows
  the themes as a list to move through with the arrow keys. The selected theme is
  applied at once as a preview but not remembered; Enter applies and remembers it,
  Esc/q/Ctrl+C restores the remembered theme (also on Ctrl+C, and the terminal must be
  left in a normal state). Apply only after the selection rests for ~100 ms, so holding
  an arrow key does not apply every theme. `--no-preview` (or `theme_preview=off` in the
  config file) applies only on Enter. Outside a terminal (pipe, script) it stays the
  plain list. Decided: build it with ncurses (part of macOS, link with `-lncurses`, no
  extra dependency); it handles arrow keys, restoring the terminal, scrolling and resizing.
- [ ] **Theme subfolders**: `themes/hacker/gibson` is the theme `hacker/gibson` (also in
  `theme=` of the config file); the list is grouped by folder; `..`, hidden folders and
  `.bak` files stay excluded. Sort the example themes into folders.

## Release and packaging

- [ ] Install the example themes with the Homebrew formula (e.g. to
  `share/jankyborders/themes`) at the next release.

## Open questions

- [ ] **`adaptive_color`**: disabled because a ScreenCaptureKit capture in the border
  process breaks the stacking order of the borders. Possible fix: take the capture in a
  short-lived helper process. Decide whether it is worth it.
- [ ] Run the monthly fork check (see `FORK-CHECK.md`).
