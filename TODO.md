# TODO

## Features

- [ ] **Focus transition**: fade the border in/out (window alpha, no redraw) or blend the
  colour over ~200 ms when the focus changes; an option such as
  `focus_animation=fade|color|off` with a duration. Compare upstream #211
  (`fade_duration`, noomz) and wiggly-sheets `f7f2920`.
- [ ] **Colour per Space**: each Space gets its own border colour, so it is clear which
  Space is shown.
- [ ] **Colour by macOS Focus mode**: e.g. another border while Do Not Disturb is on;
  first check how reliably the mode can be read.

## From the fork check (2026-12-02)

- [ ] **Border stays ~0.3 s after a window starts closing** on macOS 27: hide it on the
  Accessibility destroyed notification of the focused window (TYZRPVX `83b2f92`).
- [ ] **AeroSpace workspace switches leave ghost borders** on macOS 27: delay window
  creates by 50 ms so the destroys of the same switch run first (noomz `9a5c2d0`).
- [ ] **Memory**: each border holds a backing store as large as its window. Release the
  window of a fully transparent border (chixing `dc5a3ba`); or back only the ring with
  four strip windows (upstream #215, AnuchitO, ~12x less with `hidpi=on`). Measure first.
- [ ] **Window screenshots capture the border instead of the window** (upstream issue
  #213, confirmed 2026-12-02 on macOS 27): the window picker (⇧⌘4 + Space,
  `screencapture -iW`) takes the topmost window under the pointer by its bounds, and
  border windows are normal-level windows larger than their target. With `order=above`
  every pick gets the border window (only the border, transparent inside); with
  `order=below` only picks in the margin around a window do. Neither the sharing state,
  the activation policy, ignoring mouse events nor collection behaviours keep a window
  out of the picker. Possible fix: hide all borders while the screenshot UI is shown -
  `screencapture` then creates a full-screen window named `touchshield` at layer 1498,
  which the window create/destroy events can track like the Mission Control backdrop.
- [ ] Ideas: minimum window size filter and corner radius override (TYZRPVX `318d495`,
  `e434bb4`), window title filters by regex (wiggly-sheets `7bd23bb`), `focus=<wid>`
  pushed by a window manager (chixing `27db5a5`), fade out the focused border after a
  delay (FrankiNarvaez `5a9fa1a`).

## Release and packaging

- [ ] Install the example themes with the Homebrew formula (e.g. to
  `share/jankyborders/themes`) at the next release.

## Open questions

- [ ] **`adaptive_color`**: disabled because a ScreenCaptureKit capture in the border
  process breaks the stacking order of the borders. Possible fix: take the capture in a
  short-lived helper process. Decide whether it is worth it.
