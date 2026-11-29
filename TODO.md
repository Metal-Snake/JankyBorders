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
- [ ] **`borders --preview <theme>`**: apply a theme for a few seconds and return to the
  current one, without changing the remembered theme.

## Release and packaging

- [ ] Install the example themes with the Homebrew formula (e.g. to
  `share/jankyborders/themes`) at the next release.

## Open questions

- [ ] **`adaptive_color`**: disabled because a ScreenCaptureKit capture in the border
  process breaks the stacking order of the borders. Possible fix: take the capture in a
  short-lived helper process. Decide whether it is worth it.
- [ ] Run the monthly fork check (see `FORK-CHECK.md`).
