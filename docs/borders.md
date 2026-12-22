<!-- Generated from docs/borders.1.scd by "make docs"; do not edit. -->

# NAME

JankyBorders - A window border system for macOS

# SYNOPSIS

**borders \[options\]**

**borders** **-f**\|**--file** *\<path\>* \[*--keep* \| *--copy* \|
*--move*\]

**borders theme** \[*\<name\>* \| *\<path\>* \[*--keep* \| *--copy* \|
*--move*\] \| *--clear*\]

**borders theme** \[*--preview* \| *--no-preview*\]

**borders status**

# DESCRIPTION

**JankyBorders** draws colored borders around the windows on macOS 14
and newer, so the focused window is easy to spot. It talks to the window
server directly and is therefore faster than tools built on the
accessibility API alone. With the Accessibility permission, it also uses
that API to find the focused window more reliably (see *a11y* under
FILES) and to hide the border of a closing window at once.

This fork is tested on macOS 27.

# OPTIONS

**style=\<style\>**

> Specifies the style of the border (either *round*, *square*,
> *uniform*, or *none*).
>
> *round* (default) follows the corner radius of each window, as
> reported by the window server. If no radius is reported, 9.0 points
> are used.
>
> *uniform* draws every border with the same fixed corner radius of 9.0
> points, independent of the window. Where the window is rounded more
> strongly than that, the gap between the window corner and the border
> is filled with the border color (with a gradient, with the gradient's
> color at that corner).
>
> *square* draws square corners. The gaps between the rounded window
> corners and the border stay empty; add **corner_fill=on** to fill
> them, so the window itself looks square.

**order=\<order\>**

> Draws the border *below* (default) or *above* the window; *b* and *a*
> are accepted as short forms. Some positions draw above the window
> regardless: *inside* always, *auto* for edges moved inside at the
> screen edge.
>
> Windows in native fullscreen get no border, whatever the order;
> windows in Split View keep theirs.

**position=\<position\>**

> Controls where the border is drawn relative to the window edge.
> *inside* draws entirely over the window, *center* (default) straddles
> the edge with half of the **width** over the window, and *outside*
> draws entirely beyond it. *legacy* is the upstream
> FelixKratz/JankyBorders appearance: the border is centered on the
> window edge, but the half over the window is cut away, so only about
> half of the **width** shows outside the window; at the screen edge
> that part is simply cut off. *auto* is like *legacy*, but edges that
> would be clipped by the display boundary move inside, so a window at
> the screen edge gets a border that lies over the window on some edges
> and beside it on others.
>
> With the default *order=below* the part of the border over the window
> is hidden behind the window, so *center* and *legacy* look the same
> and match upstream. The difference shows with *order=above* (or
> through translucent window areas): *center* then covers half of the
> **width** of the window edge, *legacy* does not. *inside* is always
> drawn above the window, and *auto* draws above the window when it
> moves an edge inside.

**corner_fill=\<boolean\>**

> Only affects *style=square*. With *off* (default) the inner edge of
> the border is square and the small gaps between the rounded window
> corners and the border stay transparent, so a rounded window sits
> inside a square frame. With *on* those gaps are filled with the border
> color, so the window itself appears square, independent of **width**
> and **order**. Can also be set per window with **apply-to**.

**active_color=\<color\>**

> Sets the border color for the focused window (format: *0xAARRGGBB*).
> For instance, active_color=0xff00ff00 creates a green border.

**adaptive_color=\<mode\>**

> **Disabled in this build.** *active* and *focus* are rejected with a
> message; *off* is still accepted. Once **borders** has taken a screen
> capture, macOS ignores the relative ordering of its existing border
> windows: when an application raises its windows, their borders stay
> behind other applications' windows. The code is still present;
> building with *make EXTRA_CFLAGS=-DADAPTIVE_COLOR_ENABLED=1* turns the
> option back on. The rest of this description applies to such a build.
>
> Controls automatic contrast colors for the focused window. The default
> *off* preserves *active_color*. *active* samples pixels just inside
> each window edge and independently selects pure black or pure white
> for each edge. *focus* instead combines luminance from all usable
> edges and applies one color to the entire focused ring: *0xffe5484d*
> (#E5484D) when the window edge is bright overall, or *0xffe1e3e4*
> (#E1E3E4) when it is dark overall. The four edges never mix red and
> gray-white in *focus* mode. Inactive windows continue to use
> *inactive_color*. A recommended local example is: borders
> adaptive_color=focus active_color=0xffe5484d width=5.0.
>
> Both sampling modes require macOS screen-recording permission and are
> event-driven after focus, window creation or unhide, resize, and the
> final Space-recovery attempt. Scrolling and video playback alone do
> not trigger a new sample. In *focus* mode, invalid edges are excluded
> and the remaining usable edges still produce one color for the whole
> ring. Once a consistent color exists, a partial-edge sample cannot
> replace it; a different color must be confirmed by two complete
> successful samples. If no edge is usable or a capture or analysis
> temporarily fails, the ring keeps its previous consistent color until
> a later successful sample. Before the first successful sample, the
> entire ring falls back uniformly to *active_color*. Losing
> screen-recording permission still disables sampling and returns to
> that fallback. It uses the first color from a multi-edge
> *active_color*, or the midpoint of a gradient. This process-wide
> setting cannot be combined with *apply-to=\<window-id\>*.

**inactive_color=\<color\>**

> Sets the border color for all windows not in focus.

**background_color=\<color\>**

> Sets the background fill color for all windows (only *0xAARRGGBB*
> arguments supported). It is only drawn while the border is below the
> window, so not with *order=above*, *position=inside*, or at screen
> edges with *position=auto*.

**width=\<float\>**

> Determines the width of the border. For example, width=5.0 creates a
> border 5.0 points wide.

**hidpi=\<boolean\>**

> If set to *on*, the border will be drawn with retina resolution.

**active_only=\<boolean\>**

> If set to *on*, only the focused window receives a border. This
> reduces the number of backing surfaces kept alive and can lower memory
> usage. Since inactive borders are not kept alive in this mode,
> *inactive_color* has no visible effect. The setting can be changed at
> runtime.

**apply-to=\<window_id\>**

> Applies the other options of the same invocation only to the window
> with this window server id instead of all windows. This only works
> while an instance of **borders** is running, and only for appearance
> options (process-wide settings such as **reset** are rejected).
> Options sent later without **apply-to** still update such a window as
> well; **reset** and **theme** remove these per-window settings. For
> example, borders apply-to=1234 active_color=0xffff0000 gives window
> 1234 a red border. Tools like yabai can report the window id.

**app:***\<name\>***:***\<option\>*

> Sets an option only for the windows of one application, e.g.
> app:Terminal:active_color=0xffff3b30. *\<name\>* is the process name,
> the same as in *blacklist* (see FILES). The same options as for the
> dark and light mode can be set. A rule for an application comes after
> the settings for all windows and the options of the current mode, and
> keeps applying when those change; **apply-to** for a single window
> comes before it. Each application keeps one value per option;
> **reset** and **theme** remove the rules. In files, use \[app
> \<name\>\] sections instead (see CONFIGURATION FILES).

**dark:***\<option\>*, **light:***\<option\>*

> Sets an option only for dark or for light mode, e.g.
> dark:active_color=0xff89b4fa. borders follows the macOS appearance and
> switches immediately, also when macOS changes the mode automatically.
> Only appearance options can depend on the mode: *style*, *width*,
> *active_color*, *inactive_color*, *background_color*, *order*,
> *position* and *corner_fill*. In files, use the \[dark\] and \[light\]
> sections instead (see CONFIGURATION FILES). Each mode keeps one value
> per option; the same option given later without a mode replaces the
> values stored for both modes.

**flash**\[**=***\<color\>*\]

> Lets the border of the focused window blink, e.g. at the end of a
> script: make && borders flash. The border is drawn in the flash color,
> then only its opacity changes, so this is cheap. Without a color,
> flash_color from the config file is used (default white); flash_count
> and flash_blink_ms there set the number of blinks (default 3) and the
> length of one blink in milliseconds (default 300). A new flash ends
> one that is still running. flash is a command and cannot be used in
> theme files.

**reset**

> Resets all options to their defaults before the options that follow it
> are applied, including *active_only*, the dark and light mode options
> and the per-window settings made with **apply-to**. For example,
> borders reset width=3.0 leaves a border with the default colors and a
> width of 3.0.

**-f**, **--file** *\<path\>* \[*--keep* \| *--copy* \| *--move*\]

> Loads a configuration file (see CONFIGURATION FILES) into the running
> instance: all options are reset to their defaults and the file is
> applied. Invalid lines are reported with the file name and line number
> and are skipped. If no instance is running, one is started in the
> background. The file becomes the theme in \<config\>/config (see
> FILES), so it is used at the next start as well: a file from the
> themes folder by its name, any other file by its absolute path.
>
> A file outside the themes folder is kept where it is, copied into the
> themes folder or moved there, as set by *file_import* in
> \<config\>/config (default: keep). *--keep*, *--copy* or *--move*
> overrides that for one call. borders always prints what it did and
> where the file went. A copied or moved file is used and remembered by
> its name. If the themes folder already contains a file with that name
> and a different content, nothing is copied or moved and borders exits
> with an error.

**theme** \[*\<name\>* \| *\<path\>* \[*--keep* \| *--copy* \|
*--move*\] \| *--clear*\]

> Must be the first argument; **--theme** is accepted as the old
> spelling. Without an argument in a terminal, shows the themes as a
> list: your own from the themes folder first, then the built-in ones
> with the folder they are installed in (see FILES). The arrow keys (or
> j/k, Page Up/Down, Home/End) move the selection, and the selected
> theme is applied as a preview once the selection rests for a moment,
> without remembering it. Enter applies and remembers the selected
> theme; Esc, q or Ctrl+C restores the remembered one. *--no-preview*
> (or *theme_preview=off* in \<config\>/config) applies a theme only on
> Enter, *--preview* turns the preview on for one call. Outside a
> terminal (e.g. in a pipe) the themes are printed as a plain list.
>
> With a name, loads that theme like **--file** and sets it as theme in
> \<config\>/config. Themes in subfolders of the themes folder are named
> with their folder, e.g. *hacker/gibson*. Built-in themes are named
> *builtin/\<name\>*, e.g. *builtin/hacker/gibson*. An absolute path
> works like **--file**. *--clear* removes the theme setting and loads
> the deprecated bordersrc again, or the defaults when there is none.

**status**

> Asks the running **borders** service for its version, its program file
> and whether it has the Accessibility permission (in builds with
> *adaptive_color* also the screen-recording permission), and prints the
> answer. macOS grants these permissions per program file and checks a
> command typed in a terminal against the terminal, so only the service
> itself can tell. Never starts an instance; exits with an error when
> none is running or it does not answer (a service older than this
> command).

**--screen-capture-status**, **--request-screen-capture**

> Only in builds with *adaptive_color* (see the README), the only
> feature that needs the screen-recording permission. They check or
> request the permission for the application they run in, for example
> the terminal, not for the **borders** service, which needs it for
> itself: switch **borders** on in System Settings › Privacy & Security
> › Screen & System Audio Recording and restart it, then check with
> **borders status**. They exit without starting an instance; a normal
> start never asks, so login does not trigger the prompt.

If an instance of **borders** is already running, subsequent invocations
will update the existing process with the new arguments.

If no instance of **borders** is running and no arguments are supplied,
the theme set in \<config\>/config is used (see FILES). Without one, the
deprecated bordersrc is used as a fallback: the first file found at
\$XDG_CONFIG_HOME/borders/bordersrc (when XDG_CONFIG_HOME is absolute),
\$HOME/.config/borders/bordersrc, or \$HOME/.bordersrc (see
CONFIGURATION FILES).

Invalid options are reported and ignored; the valid options of the same
call or file are still applied.

# CONFIGURATION FILES

Themes, files given to **--file** and bordersrc are option lists.
Scripts in the old format are converted, never run.

An **option list** has one option per line, written exactly as on the
command line. Empty lines and lines starting with \# are ignored, and a
value may be wrapped in double quotes. borders reads it itself and
applies it as a whole. **apply-to** is not supported in files. Example:

> \# neon\
> style=round\
> width=12.0\
> hidpi=on\
> active_color=glow(0xff00ffd5)

Options can depend on the macOS appearance: lines after a **\[dark\]**
or **\[light\]** line only apply in that mode, lines before the first
section in both. Example:

> style=round\
> width=6.0\
> \[dark\]\
> active_color=0xff89b4fa\
> \[light\]\
> active_color=0xff1e66f5

Lines after an **\[app** *\<name\>***, ...\]** line only apply to the
windows of those applications (see **app:***\<name\>***:***\<option\>*).
Example:

> \[app Terminal, iTerm2\]\
> active_color=0xffff3b30\
> width=12.0

Unknown sections are reported and their lines ignored. A file is read up
to 64 KB and 1024 options; options beyond that are reported and ignored.

A **script in the old format** is a shell script that calls **borders**
itself, as in upstream JankyBorders; a file counts as one when its first
line starts with \#! or when it contains **borders** as a command.
borders never runs it, but converts it into an option list: **borders**
calls (also with *exec*, a trailing *&*, line continuations and several
calls), quoted values, comments and the upstream array style (options=(
... ) with borders "\${options\[@\]}") are supported. Scripts that need
a shell (variables, \$(...), *if*, pipes, other commands) cannot be
converted; borders then names the line and changes nothing.

What happens to the file, always reported by borders:

> **theme** *\<name\>*, or **--file** with *keep*: the file is converted
> in place, the original script is saved next to it as *\<file\>.bak*.\
> **--file** with *copy* or *move*: the converted options are saved in
> the themes folder, the original script is left unchanged where it is.\
> At start-up: the file is converted for that start only and left
> unchanged, with a hint to convert it.

If *\<file\>.bak* already exists with a different content, nothing is
changed. Backups (files ending in .bak) are not listed as themes.

# FILES

\<config\> is \$XDG_CONFIG_HOME/borders when XDG_CONFIG_HOME is an
absolute path, otherwise \$HOME/.config/borders.

*\<config\>/themes/*

> Your themes: configuration files for **theme** *\<name\>*. While
> borders runs, the active theme (or the bordersrc in use) is applied
> again as soon as its file is saved, so it can be tuned in an editor;
> options set later on the command line are reset by that. Subfolders
> group them; a theme in *themes/hacker/gibson* is called
> *hacker/gibson*. Hidden files and folders and backups (ending in .bak)
> are skipped.

*\<prefix\>/share/jankyborders/themes/*

> The built-in themes installed with borders (Homebrew: *\$(brew
> --prefix jankyborders)/share/jankyborders/themes*; a build from source
> uses the *themes* folder of the checkout). They are selected as
> *builtin/\<name\>*, so they never clash with your own themes; a folder
> named *builtin* in your themes folder is therefore skipped. To change
> one, copy it into your themes folder. They are never changed by
> borders.

*\<config\>/config*

> Settings of borders itself, one *key=value* per line, \# for comments.
> **theme** and **--file** only change the *theme* line and keep
> everything else. Unknown lines are reported and ignored. Settings:
>
> *theme=\<name\>\|\<path\>*\
> The theme used at start-up: a file in the themes folder or an absolute
> path. If it no longer exists, borders warns and falls back to
> bordersrc.
>
> *file_import=keep\|copy\|move*\
> What **--file** does with a file outside the themes folder (default:
> keep).
>
> *theme_preview=on\|off*\
> Whether the theme list of **theme** previews the selected theme
> (default: on).
>
> *builtin_themes=on\|off*\
> Whether the built-in themes are listed and can be selected (default:
> on).
>
> *blacklist=\<application_list\>*\
> Applications that get no border, e.g. blacklist="Safari,kitty".
>
> *whitelist=\<application_list\>*\
> When set, only these applications get a border. Empty or missing: off
> (default).
>
> Both lists are process names separated by commas. They replace the
> options of the same name, which are now ignored with a message on the
> command line and in theme files: which applications get a border is
> not part of the appearance, and switching themes reset the lists.
>
> *a11y=on\|off*\
> Whether borders uses the accessibility API when it has the
> Accessibility permission (default: on): to find the focused window
> (more reliable than the WindowServer with tools such as yabai or
> AeroSpace that focus a window without raising it) and to hide the
> border of a closing window at once. Without the permission, the
> WindowServer is used. Replaces the option *ax_focus*, which is now
> ignored with a message.
>
> *a11y_prompt=on\|off*\
> Whether the service asks for the permission at start-up while it is
> missing (default: on). macOS ties the permission to the exact program
> file, so an update loses it; borders asks once per program file, so
> once after each update. Up to macOS 27.2 a dialog leads to System
> Settings › Privacy & Security › Accessibility (Device Control and Data
> Access on macOS 27). macOS 27.3 shows no dialog: the list is called
> System & App Protection Override there, and borders appears under + ›
> Recently Requested. Once granted, the permission is used without a
> restart. **borders status** and the log show whether the running
> service has it ("no accessibility permission" or "accessibility
> permission granted").
>
> *a11y_asked=\<path\>*\
> Written by borders: the program file it last asked the permission for,
> since macOS does not tell whether the user allowed it. Remove the line
> to be asked again at the next start.
>
> *flash_color=\<color\>*\
> The color of **flash** (default: white). Gradients and glow are
> allowed.
>
> *flash_count=\<number\>*\
> How often **flash** blinks, 1 to 20 (default: 3).
>
> *flash_blink_ms=\<milliseconds\>*\
> The length of one blink, on and off together, 50 to 2000 (default:
> 300).
>
> Changes to this file take effect at once while borders runs.
>
> A command of a newer version than the running borders makes it replace
> itself with the updated program, which then loads the theme (or the
> options it was started with) and applies the command.

*\<config\>/bordersrc*

> Deprecated. Used at start-up only when no theme is set, with a
> warning. Move it into the themes folder and select it with **theme**.

# NOMENCLATURE

**\<float\>**

> A floating point number.

**\<boolean\>**

> Either *on* or *off*.

**\<mode\>**

> For *adaptive_color*, either *off* (the default), *active*, or
> *focus*.

**\<style\>**

> Either *round*, *square*, *uniform*, or *none*. The *none* style
> disables borders without stopping the running process, so a later
> style update can enable them again.

**\<order\>**

> Either *below* or *above* (short: *b*, *a*).

**\<window_id\>**

> The window server id of a window (an integer).

**\<position\>**

> Either *center* (default), *inside*, *outside*, *legacy*, or *auto*.

**\<color\>**

> A color formatted as *0xAARRGGBB*, where *A* is the alpha channel, *R*
> the red channel, *G* the green channel and *B* the blue channel. All
> constituents take a base 16 number, i.e. *0-F*.
>
> For active and inactive borders, a comma-separated list can color each
> edge independently: one color applies to every edge, two colors apply
> to the top and bottom edges (the other edges are hidden), and four
> colors apply to the top, right, bottom, and left edges. Adjacent
> colors meet at 45-degree corners. Per-edge colors can also be wrapped
> in *glow(...)*. Background colors remain single-color only.
>
> The color argument can take the special values:\
> *gradient(top_left=0xAARRGGBB,bottom_right=0xAARRGGBB)*\
> *gradient(top_right=0xAARRGGBB,bottom_left=0xAARRGGBB)*\
> *gradient(top=0xAARRGGBB,bottom=0xAARRGGBB)*\
> *gradient(left=0xAARRGGBB,right=0xAARRGGBB)*\
> *gradient(angle=\<degrees\>,0xAARRGGBB,0xAARRGGBB\[,...\])*\
> *glow(0xAARRGGBB\[,0xAARRGGBB...\])*\
> *glow(\<gradient\>)*\
> (You might need to quote these arguments depending on your shell)
>
> A gradient can have up to eight colors, evenly spaced: the colors
> between the start and the end key are the middle ones, e.g.
> gradient(top=0xfff9f871,0xffff2a6d,bottom=0xff7b2cbf). With *angle*,
> the gradient runs at that angle as in CSS: 0 from the bottom to the
> top, 90 from the left to the right, 180 from the top to the bottom.
>
> The glow color for a gradient is the alpha-weighted blend of all its
> colors.

**\<application_list\>**

> A comma separated list of application names. This argument should be
> quoted.

# BUGS

Report them at https://github.com/Metal-Snake/JankyBorders/issues.

# AUTHORS

This fork is maintained by Metal-Snake
(https://github.com/Metal-Snake/JankyBorders). JankyBorders was created
by Felix Kratz (https://github.com/FelixKratz/JankyBorders).
