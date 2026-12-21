# JankyBorders

<img align="right" width="50%" src="images/screenshot.png" alt="Screenshot">

*JankyBorders* draws colored borders around the windows on macOS, so the
focused window is easy to spot. It talks to the window server directly and is
therefore faster than tools built on the accessibility API alone. When borders
has the Accessibility permission, it also uses that API, to find the focused
window more reliably and to hide the border of a closing window at once.

This is a fork of [FelixKratz/JankyBorders](https://github.com/FelixKratz/JankyBorders),
based on [qeesung/JankyBorders](https://github.com/qeesung/JankyBorders). It
adds themes with a picker and live preview, a simpler configuration format,
dark/light mode and per-application settings; see [CHANGELOG.md](CHANGELOG.md).
It needs macOS 14 or newer and is tested on macOS 27.

## Install

This fork is installed from a Homebrew tap. The command is still called
`borders`:
```bash
brew tap metal-snake/tap
brew install metal-snake/tap/jankyborders
brew services start jankyborders     # start now and at every login
```

Upstream JankyBorders (`felixkratz/formulae/borders`) installs the same command,
so only one of the two can be installed.

`brew upgrade` restarts the `jankyborders` service, so the new version runs at
once. borders started in another way (e.g. from a `yabairc`) replaces itself
with the updated program the next time a `borders` command reaches it.

### Accessibility permission

borders works without the Accessibility permission, but with it, it finds the
focused window more reliably and hides the border of a closing window at once.
macOS ties the permission to the exact program file, so every update loses it.
The service therefore asks for it once per program file, that is once after
each update. Up to macOS 27.2 a dialog leads to System Settings › Privacy &
Security › Accessibility (on macOS 27 called *Device Control and Data
Access*). macOS 27.3 shows no dialog; the list is now called *System & App
Protection Override* (the one now called *Accessibility* is only for
assistive apps such as screen readers), and borders appears there under `+` ›
*Recently Requested*. Switch `borders` on; it is used at once, without a
restart, and `borders status` shows whether the service has it.
Entries for older versions no longer apply and can be removed with `–`.

Three lines in `~/.config/borders/config` control this (`a11y` is the usual
short form of *accessibility*):
- `a11y=off` does not use the accessibility API at all, and never asks.
- `a11y_prompt=off` uses the permission when it is there, but never asks.
- `a11y_asked` is written by borders: macOS does not tell whether you allowed
  it, so borders remembers the program it asked for. Remove the line to be
  asked again at the next start.

`borders status` asks the running service whether it has the permission
(a check in the terminal would only see the terminal's permissions). The log
tells it as well: look for `no accessibility permission` or `accessibility
permission granted` in `$(brew --prefix)/var/log/jankyborders/borders.out.log`.

### Build from source

```bash
make
./bin/borders
```

`make test` runs the unit tests. The man page is written in
`docs/borders.1.scd`; `make docs` renders it into `docs/borders.1` and
`docs/borders.md` (needs `scdoc` and `pandoc`). The binary is not installed anywhere; copy or
link `bin/borders` to a directory in your `PATH` if you want to start it by
name.

## Starting borders

Use only one way to start borders at a time (for example not both
`brew services` and a `yabairc` entry), since all instances share the same
command port. Started without options, borders uses the theme chosen with
`borders theme` (see below).

- **As a service:** `brew services start jankyborders`.
- **With yabai:** add to the very end of your `yabairc`:
  ```bash
  borders &
  ```
- **With AeroSpace:** add to your `aerospace.toml`:
  ```toml
  after-startup-command = ['exec-and-forget borders']
  ```

Options can also be given at start-up, e.g.
`borders active_color=0xffe1e3e4 inactive_color=0xff494d64 width=5.0`.

## Themes

Pick a theme from a list:
```bash
borders theme
```
Move with the arrow keys; the selected theme is shown at once without being
remembered. Enter keeps it, Esc goes back. `--no-preview` (or
`theme_preview=off` in the settings file) applies a theme only on Enter.

The chosen theme is stored in `~/.config/borders/config` and used whenever
borders starts without options. If no instance is running, `borders theme`
starts one in the background.

```bash
borders theme                        # pick a theme from a list
borders theme builtin/neon           # apply a theme by name
borders --file ~/x.conf              # apply any file (short: -f)
borders --file ~/x.conf --copy       # ... and copy it into the themes folder
borders theme --clear                # remove the theme setting
```

### Built-in themes

borders comes with these themes, all with dark and light mode variants:
`neon`, `square`, `colors/rainbow`, `hacker/acid-burn`,
`hacker/crash-override`, `hacker/gibson`, `hacker/hack-the-planet`,
`matrix/matrix`, `matrix/matrix-rain`, `matrix/red-pill`, `nature/aurora`,
`nature/fire`, `nature/sunset`, `retro/amber-crt`, `retro/outrun`,
`retro/synthwave` and `retro/vaporwave`.

Their names start with `builtin/`, so they never clash with your own themes:
```bash
borders theme builtin/hacker/gibson  # the built-in theme
borders theme neon                   # your own theme "neon", if you have one
```
The list in `borders theme` shows them below your own themes, together with
the folder they are installed in: `$(brew --prefix jankyborders)/share/jankyborders/themes`
with Homebrew, the `themes` folder of the checkout for a build from source.
`builtin_themes=off` in the settings file hides them.

### Your own themes

Your themes live in `~/.config/borders/themes` (or
`$XDG_CONFIG_HOME/borders/themes`), also in subfolders: a theme in a subfolder
is named with its folder, e.g. `borders theme work/calm`. The folder name
`builtin` is reserved and skipped.

The easiest start is a copy of a built-in theme:
```bash
mkdir -p ~/.config/borders/themes
cp "$(brew --prefix jankyborders)/share/jankyborders/themes/neon" ~/.config/borders/themes/my-neon
borders theme my-neon
```

While borders runs, saving the active theme file applies it again at once, so
colours can be tuned in an editor without running `borders theme` each time.

A file given to `--file` that is not in the themes folder stays where it is.
Pass `--copy` or `--move` after `--file`, or set `file_import=copy` or
`file_import=move` in the settings file, to copy or move it into the themes
folder instead. borders always prints what it did.

## Configuration

A theme file is a list of options, one per line, exactly as on the command
line. Empty lines and lines starting with `#` are ignored, and a value may be
wrapped in double quotes. Invalid lines are reported with file name and line
number and skipped.
```
style=round
width=6.0
hidpi=off
active_color=0xffe2e2e3
inactive_color=0xff414550
```

### Dark and light mode

Lines after `[dark]` or `[light]` only apply in that mode; borders switches
immediately when macOS changes the mode:
```
style=round
width=6.0

[dark]
active_color=0xff89b4fa
inactive_color=0x55313244

[light]
active_color=0xff1e66f5
inactive_color=0x55ccd0da
```
On the command line, the same is written as `dark:active_color=...` or
`light:active_color=...`.

### Per application

Lines after `[app <name>]` only apply to the windows of that application
(several names separated by commas). The name is the process name, as in
`blacklist` in the settings file:
```
[app Terminal, iTerm2]
active_color=0xffff3b30
width=12.0
```
On the command line: `borders app:Terminal:active_color=0xffff3b30`.

### Changing options while borders runs

Running `borders` with options while an instance is running changes that
instance. Start with `reset` to begin from the defaults instead of the
current settings, e.g. `borders reset width=3.0`.

### All options

A theme file with every option at its default value; copy what you need.
```bash
# Shape of the border: round (follows each window's corner radius),
# uniform (always 9 pt), square, or none (hides all borders).
style=round

# square only: on fills the gaps at rounded window corners.
corner_fill=off

# Where the border lies: center (half over the window edge), inside,
# outside, legacy (like upstream JankyBorders) or auto.
position=center

# below or above the window.
order=below

# Width in points.
width=4.0

# Colours as 0xAARRGGBB. Also possible: one per edge
# (0xTOP,0xRIGHT,0xBOTTOM,0xLEFT), gradient(top_left=A,bottom_right=B),
# gradient(top=A,B,C,bottom=D) with up to eight colours,
# gradient(angle=135,A,B,C), and glow(...) around any of these.
active_color=0xffe1e3e4
inactive_color=0x00000000

# Fill behind the window (no gradients); only drawn with order=below.
background_color=0x00000000

# Retina resolution: on or off.
hidpi=off

# on: only the focused window gets a border.
active_only=off

[dark]
# Options here apply only in dark mode, e.g.:
# active_color=0xff00ffd5

[light]
# ... and these only in light mode:
# active_color=0xff00a896

[app Terminal, iTerm2]
# Options here apply only to these applications, e.g.:
# width=6.0
```

### Settings of borders itself

`~/.config/borders/config` (or `$XDG_CONFIG_HOME/borders/config`) holds the
settings of borders itself, here with their defaults:
```bash
# The theme used at start-up, set by "borders theme" and "borders --file":
# a theme name or an absolute path.
# theme=builtin/neon

# What "borders --file" does with a file outside the themes folder:
# keep, copy or move.
file_import=keep

# The theme list applies the selected theme at once: on or off.
theme_preview=on

# List and allow the built-in themes: on or off.
builtin_themes=on

# Applications without a border, or the only ones with one, as comma
# separated process names (empty: off).
# blacklist="Leader Key,CleanShot"
# whitelist="Terminal,iTerm2"

# Use the accessibility API (a11y) when borders has the permission: it finds
# the focused window more reliably (e.g. with yabai or AeroSpace) and hides
# the border of a closing window at once. on or off.
a11y=on

# Ask for the permission at start-up while it is missing, once per program
# file (after each update): on or off.
a11y_prompt=on

# Written by borders: the program it last asked the permission for.
# Remove the line to be asked again.
# a11y_asked=/opt/homebrew/Cellar/jankyborders/<version>/bin/borders

# "borders flash": colour (also gradients and glow), number of blinks (1-20)
# and length of one blink in ms (50-2000).
flash_color=0xffffffff
flash_count=3
flash_blink_ms=300
```

## Flash the focused border

`borders flash` lets the border of the focused window blink, for example when
a long command is done:
```bash
make && borders flash || borders flash=0xffff3b30
```
Colour, number of blinks and length of a blink are set in the settings file
(see above).

## Coming from upstream JankyBorders

- `bordersrc` (`~/.config/borders/bordersrc`,
  `$XDG_CONFIG_HOME/borders/bordersrc` or `~/.bordersrc`) is deprecated. It is
  still used, with a warning, when no theme is set; move it into the themes
  folder and select it with `borders theme <name>`.
- Shell scripts in the upstream format (files that call `borders` themselves)
  are never run. borders converts them into option lists instead: in place
  with the original kept as `<file>.bak` (`borders theme`, or `--file` with
  `--keep`), or into the themes folder with the original left untouched
  (`--file` with `--copy` or `--move`). Scripts that need a shell, e.g. with
  variables or `if`, cannot be converted; borders names the line and changes
  nothing.
- `position=legacy` draws the border like upstream JankyBorders.
- `borders --theme` still works as the old spelling of `borders theme`.
- `blacklist` and `whitelist` belong in `~/.config/borders/config`; in a
  theme or on the command line they are ignored with a message.
- `ax_focus` is ignored with a message; the accessibility API is switched
  with `a11y=on|off` in `~/.config/borders/config` (on by default).

## Adaptive color (disabled)

`adaptive_color=active` and `adaptive_color=focus` colour the focused border
to contrast with the window's edges. They are rejected in this build:
once borders has taken a screen capture, macOS ignores the relative ordering
of its border windows, so borders stay behind other applications' windows.
`adaptive_color=off` is still accepted. The code is still present; build with
`make clean && make EXTRA_CFLAGS=-DADAPTIVE_COLOR_ENABLED=1` to try it. The
man page describes the modes and the screen-recording permission they need;
only such a build has `borders --screen-capture-status` and
`borders --request-screen-capture`.

## Documentation

`man borders` describes every option and command; it is installed with the
Homebrew formula. The same text is in [docs/borders.md](docs/borders.md)
for reading on GitHub. Report problems at
[Metal-Snake/JankyBorders/issues](https://github.com/Metal-Snake/JankyBorders/issues).
