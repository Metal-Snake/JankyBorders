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

- [ ] **AeroSpace workspace switches leave ghost borders** on macOS 27: delay window
  creates by 50 ms so the destroys of the same switch run first (noomz `9a5c2d0`).
- [ ] **Memory**: each border holds a backing store as large as its window. Release the
  window of a fully transparent border (chixing `dc5a3ba`); or back only the ring with
  four strip windows (upstream #215, AnuchitO, ~12x less with `hidpi=on`). Measure first.
- [ ] Ideas: minimum window size filter and corner radius override (TYZRPVX `318d495`,
  `e434bb4`), window title filters by regex (wiggly-sheets `7bd23bb`), `focus=<wid>`
  pushed by a window manager (chixing `27db5a5`), fade out the focused border after a
  delay (FrankiNarvaez `5a9fa1a`).

## Next release

- [ ] Publish `packaging/homebrew/jankyborders.rb` to the tap (with the new `url` and
  `sha256`): it restarts the service after `brew upgrade` (`post_install`) and its
  caveats describe the built-in themes.

## Open questions

- [ ] **`adaptive_color`**: disabled because a ScreenCaptureKit capture in the border
  process breaks the stacking order of the borders. Possible fix: take the capture in a
  short-lived helper process. Decide whether it is worth it.
