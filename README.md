# JankyBorders

<img align="right" width="50%" src="images/screenshot.png" alt="Screenshot">

*JankyBorders* is a lightweight tool designed to add colored borders to
user windows on macOS 14.0+. It enhances the user experience by visually
highlighting the currently focused window without relying on the accessibility
API, thereby being faster than comparable tools.

This is a fork of [FelixKratz/JankyBorders](https://github.com/FelixKratz/JankyBorders),
based on [qeesung/JankyBorders](https://github.com/qeesung/JankyBorders). It adds
themes, a simpler configuration format and dark/light mode support; see
[CHANGELOG.md](CHANGELOG.md). It is tested on macOS 27; the upstream project
targets macOS 14.0 and newer.

## Usage
### Install
This fork is available from a Homebrew tap. The command is still called
`borders`:
```bash
brew tap metal-snake/tap
brew install metal-snake/tap/jankyborders
```

Upstream JankyBorders (`felixkratz/formulae/borders`) installs the same command,
so only one of the two can be installed.

`brew upgrade` restarts the `jankyborders` service. borders started in another
way (e.g. from a `yabairc`) replaces itself with the updated program the next
time a `borders` command reaches it.

#### Build from source

To build it yourself, compile it and run the resulting binary:

```bash
make
./bin/borders
```

`make test` runs the unit tests. The binary is not installed anywhere; copy or
link `bin/borders` to a directory in your `PATH` if you want to start it by
name. Use only one way to start `borders` at a time (for example not both
`brew services` and a `yabairc` entry), since all instances share the same
command port.

For a comprehensive overview of all available options and commands, consult the
man page: `man borders`. A rendered version of the man page is available in the
[Wiki](https://github.com/FelixKratz/JankyBorders/wiki/Man-Page).

### Bootstrap with yabai
For example, if you are using `yabai`, you could add:
```bash
borders active_color=0xffe1e3e4 inactive_color=0xff494d64 width=5.0 &
```
to the very end of your `yabairc`. This will start the borders with the
specified options along with yabai.

### Bootstrap with AeroSpace
You could add:
```toml
after-startup-command = [
  'exec-and-forget borders active_color=0xffe1e3e4 inactive_color=0xff494d64 width=5.0'
]
```
to your `aerospace.toml`. This will start borders with the specified options
along with AeroSpace.

### Bootstrap with brew
If you want to run this as a separate service, you could use:
```bash
brew services start metal-snake/tap/jankyborders
```

### Configuring the appearance
You can either configure the appearance directly when starting the borders
process (as shown in "Bootstrap with yabai") or use a configuration file.
The appearance can be adapted at any point in time.

#### Using configuration files (Optional)
Configurations live as themes in `$HOME/.config/borders/themes` (or
`$XDG_CONFIG_HOME/borders/themes`; a relative `XDG_CONFIG_HOME` is ignored, as
required by the XDG Base Directory specification). A configuration file is a list of options, one per line, exactly as on the
command line. Empty lines and lines starting with `#` are ignored, and a value
may be wrapped in double quotes:
```
# $HOME/.config/borders/themes/grey
style=round
width=6.0
hidpi=off
active_color=0xffe2e2e3
inactive_color=0xff414550
blacklist="Leader Key,CleanShot"
```

Invalid lines are reported with file name and line number and skipped.

Colors and other appearance options can follow the macOS dark and light mode.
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

Rules per application work the same way: lines after `[app <name>]` only
apply to the windows of that application (several names separated by
commas). The name is the process name, as in `blacklist`:
```
[app Terminal, iTerm2]
active_color=0xffff3b30
width=12.0
```
On the command line: `borders app:Terminal:active_color=0xffff3b30`.
Shell scripts in the upstream format (files that call `borders` themselves)
are never run. borders converts them into option lists instead: in place
with the original kept as `<file>.bak` (`borders theme`, or `--file` with `keep`),
or into the themes folder with the original left untouched (`--file` with
`copy` or `move`). It always prints what it did. Scripts that need a shell,
e.g. with variables or `if`, cannot be converted; borders names the line and
changes nothing.

#### Themes
The `themes` folder of this repository has ready-made themes, sorted into
subfolders: `neon`, `square`, `colors/` (`rainbow`), `hacker/` (`acid-burn`,
`crash-override`, `gibson`, `hack-the-planet`), `matrix/` (`matrix`,
`matrix-rain`, `red-pill`), `nature/` (`aurora`, `fire`, `sunset`) and
`retro/` (`amber-crt`, `outrun`, `synthwave`, `vaporwave`), all with dark and
light mode variants. They are built in: `borders theme` lists them below your
own themes, together with the folder they are installed in
(`$(brew --prefix jankyborders)/share/jankyborders/themes` with Homebrew, the
`themes` folder of the checkout for a build from source). Their names start
with `builtin/`, so they never clash with your own:
```bash
borders theme builtin/neon            # the built-in theme
borders theme builtin/hacker/gibson
borders theme neon                    # your own theme "neon", if you have one
```
To change a built-in theme, copy it into your themes folder:
```bash
mkdir -p ~/.config/borders/themes
cp "$(brew --prefix jankyborders)/share/jankyborders/themes/neon" ~/.config/borders/themes/my-neon
```
The folder name `builtin` in your themes folder is reserved and skipped.
`builtin_themes=off` in the config file hides the built-in themes.

In a terminal, `borders theme` shows the themes as a list: move with the
arrow keys, and the selected theme is shown at once without being remembered.
Enter keeps it, Esc goes back. `--no-preview` (or `theme_preview=off` in the
config file) applies a theme only on Enter. A theme in a subfolder is named
with its folder, e.g. `borders theme hacker/gibson`.

While borders runs, saving the active theme file applies it again at once, so
colours can be tuned in an editor without running `borders theme` each time.

Put configuration files into `$HOME/.config/borders/themes` (or
`$XDG_CONFIG_HOME/borders/themes`) and switch between them at any time:
```bash
borders theme            # pick a theme from a list, with a live preview
borders theme neon       # reset to the defaults and apply the theme "neon"
borders --file ~/x.conf   # the same for any file (short: -f)
borders --file ~/x.conf --copy   # ... and copy it into the themes folder
borders theme --clear    # remove the theme setting
```
The choice is stored as `theme=<name>` (or an absolute path for `--file`) in
`$HOME/.config/borders/config`, the settings file of borders itself, and used
whenever `borders` starts without options. If no instance is running,
`borders theme` and `borders --file` start one in the background.
`borders --theme` still works as the old spelling of `borders theme`.

A file given to `--file` that is not in the themes folder is kept where it is
by default. Set `file_import=copy` or `file_import=move` in the config file to
copy or move such files into the themes folder instead, or pass `--keep`,
`--copy` or `--move` after `--file` for a single call. borders always prints
what it did, for example
`Copied /Users/me/x.conf to /Users/me/.config/borders/themes/x.conf`.

`bordersrc` from upstream JankyBorders (`$HOME/.config/borders/bordersrc`,
`$XDG_CONFIG_HOME/borders/bordersrc` or `$HOME/.bordersrc`) is deprecated. It
is still used, with a warning, when no theme is set; move it into the themes
folder and select it with `borders theme <name>`.

#### All options

A theme file with every option at its default value; copy what you need.
Lines starting with `#` are comments, values with spaces go in quotes.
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
# Use the accessibility API to find the focused window. on by default
# when borders has the accessibility permission.
# ax_focus=on
# Applications without a border, or the only ones with one:
# blacklist="Safari,kitty"
# whitelist="Terminal"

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

The settings of borders itself, `~/.config/borders/config`, with their
defaults:
```bash
# The theme used at start-up, set by "borders theme" and "borders --file":
# a theme name or an absolute path.
# theme=neon
# What "borders --file" does with a file outside the themes folder:
# keep, copy or move.
file_import=keep
# The theme list applies the selected theme at once: on or off.
theme_preview=on
# List and allow the built-in themes: on or off.
builtin_themes=on
# "borders flash": colour (also gradients and glow), number of blinks (1-20)
# and length of one blink in ms (50-2000).
flash_color=0xffffffff
flash_count=3
flash_blink_ms=300
```

#### Adapting the focused border to window-edge colors

> **Disabled in this build.** `adaptive_color=active` and
> `adaptive_color=focus` are rejected with a message; `adaptive_color=off` is
> still accepted. Once `borders` has taken a screen capture, macOS ignores the
> relative ordering of its existing border windows: when an application raises
> its windows, their borders stay behind other applications' windows. The code
> is still present. To turn the option back on, build with
> `make clean && make EXTRA_CFLAGS=-DADAPTIVE_COLOR_ENABLED=1`. The rest of
> this section describes such a build.

Adaptive color is disabled by default. It provides two process-wide sampling
modes. `active` keeps the high-contrast behavior and independently chooses
pure black or pure white for each edge. `focus` combines the luminance from all
usable edges and applies one color to the entire focused ring: `0xffe5484d`
(#E5484D) when the window edge is bright overall, or `0xffe1e3e4` (#E1E3E4)
when it is dark overall. The four edges never mix red and gray-white in
`focus` mode. Inactive borders continue to use `inactive_color`.

For a comfortable local focus ring, use:

```bash
borders adaptive_color=focus active_color=0xffe5484d width=5.0
```

`adaptive_color` is a process-wide setting and cannot be combined with
`apply-to=<window-id>`.

Both sampling modes are event-driven: they run after focus, window creation or
unhide, resize, and the final Space-recovery attempt. They intentionally do not
capture continuously, so scrolling and video playback alone do not update the
border. In `focus` mode, invalid edges are excluded and the remaining usable
edges still produce one color for the whole ring. Once a consistent color has
been established, a partial-edge sample cannot replace it; a different color
must be confirmed by two complete successful samples. If no edge is usable or
a capture or analysis temporarily fails, the ring keeps its previous consistent
color until a later successful sample. Before the first successful sample, the
entire ring falls back uniformly to `active_color`. A
multi-edge `active_color` uses its first color for this fallback; a gradient uses
its midpoint color. Losing screen-recording permission still disables sampling
and returns to the configured fallback.

Both sampling modes require macOS screen-recording permission. `borders` never
opens the permission prompt on a normal start. Check or request the permission
explicitly, then restart `borders` after granting it in System Settings. macOS
attaches the permission to the binary or to the application that starts it
(for example the terminal), so check it in the same way you start `borders`:

```bash
borders --screen-capture-status
borders --request-screen-capture
```

#### Flash the focused border
`borders flash` lets the border of the focused window blink, for example when
a long command is done:
```bash
make && borders flash || borders flash=0xffff3b30
```
The colour, the number of blinks and the length of one blink are set in
`~/.config/borders/config`: `flash_color=0xffffffff`, `flash_count=3`,
`flash_blink_ms=300` (the defaults).

#### Updating the border properties during runtime
If a `borders` process is already running, invoking a new `borders` instance
with any combination of the available options will update the properties of
the already running instance. Start with `reset` to begin from the defaults
instead of the current settings, e.g. `borders reset width=3.0`.

## Documentation
Local documentation is available as `man borders` and as a rendered version in
the [Wiki](https://github.com/FelixKratz/JankyBorders/wiki/Man-Page).
