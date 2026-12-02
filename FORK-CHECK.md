# Fork check

Last check: 2026-12-02

Once a month, upstream [FelixKratz/JankyBorders](https://github.com/FelixKratz/JankyBorders)
and all its forks - forks of forks too, among them
[qeesung/JankyBorders](https://github.com/qeesung/JankyBorders), which this fork is based
on - are checked for work worth taking. What is watched is set in
`scripts/fork-check.conf`; `scripts/fork-check.sh` is generic and comes from the
`fork-check` skill (replace it with a newer copy from there, keep the conf). A
SessionStart hook in Claude Code (`scripts/fork-check.sh hook`, set up in the user's own
settings) reminds when the date above is more than a month old, or missing.

## How to check

1. `scripts/fork-check.sh changed` lists every branch that is new or moved since
   `scripts/fork-heads.tsv` (repository, branch, old head or `new`). It takes under a
   minute.
2. `scripts/fork-check.sh upstream` lists upstream's pull requests and issues opened or
   updated since the last check. Issues count too: they show bugs other people hit on new
   macOS versions. Earlier ones are in [docs/upstream-audit.md](docs/upstream-audit.md).
3. For each new or moved branch, read the new commits:
   `gh api repos/<owner>/<repo>/compare/<old>...<new>`, or, for a new branch,
   `gh api repos/FelixKratz/JankyBorders/compare/main...<owner>:<repo>:<branch>`. Most
   new forks have no commits of their own. Many forks are based on qeesung's `main`;
   compare those against `qeesung:JankyBorders:main` to see only their own commits.
   Never build or run fork code without asking.
4. Worth taking: fixes for new macOS versions (Mission Control, Spaces, fullscreen,
   SkyLight / window server changes), crashes, leaks and flicker, focus and ordering
   bugs, performance, and options that fit this fork's configuration format. Not: build
   or packaging changes for other installers, Homebrew formula changes of other taps,
   features that need private APIs we don't use yet without a clear benefit.
5. Licence: upstream and its forks are GPL-3.0, like this fork; code may be taken with
   the source named in the commit message.
6. Write the findings as `TODO.md` items (naming the source) or into "Decided", update
   "State" below, set "Last check", then `scripts/fork-check.sh snapshot`, and commit all
   three files.

For a full review of every branch (as at the first check), `scripts/fork-check.sh ahead`
lists all branches with commits upstream's `main` lacks (the default branch of the
fork network's root), newest first, without cloning.

## State

As of 2026-12-02 (first full review):

- All 77 branches with commits of their own (`ahead`) and upstream's pull requests and
  issues since 2026-09-01 were reviewed; `scripts/fork-heads.tsv` holds the heads as of
  this date.
- Upstream `main` is still `a7297ca` (v1.9.0). Open pull requests: #196, #210, #211,
  #212, #215.
- Active forks to keep an eye on: wiggly-sheets (own 2.x releases, based on qeesung),
  TYZRPVX and FrankiNarvaez (based on qeesung), noomz, chixing, AnuchitO.

## Decided

2026-12-02, first review:

- Taken (2026-12-02, own code after the commits named): radius 0 from the window server
  kept (noomz `0a0362f`), edge-clamped borders with `position=auto` (TYZRPVX `4d2a0a7`).
  Upstream issue #213 (window screenshots show only the border) fixed with ring-shaped
  border windows. Hiding the border when its window starts closing (TYZRPVX `83b2f92`),
  with a fix: a window that is only ordered out keeps its border hidden.
- Taken as `TODO.md` items: hiding the border when
  its window starts closing (TYZRPVX `83b2f92`), AeroSpace ghost borders (noomz
  `9a5c2d0`), less memory per border (upstream #215 by AnuchitO, chixing `dc5a3ba`), and
  the black screenshots of upstream issue #213. Ideas: minimum window size and corner
  radius overrides (TYZRPVX `318d495`, `e434bb4`), window title filters (wiggly-sheets
  `7bd23bb`, olegtarasov `regex`), `focus=<wid>` from a window manager (chixing
  `27db5a5`), fade out the focused border after a delay (FrankiNarvaez `5a9fa1a`).
  `fade_duration` (#211, noomz) is noted at the Focus transition item.
- Already in this fork (via qeesung or own work): the macOS 27 Mission Control fixes
  (#210, izbushka, ishmukhamet, michaellee4, thalesmello, admk, noomz), the Firefox
  `order=above` flicker (#212, eudypte), packed spawn payloads (wiggly-sheets
  `908308f`, TYZRPVX `a93ba78`, EniumRaphael), one shared connection (noomz `efef64f`),
  active-only (#196), IPC hardening (SNBest1), mutex and context leaks (tlvenn,
  xesrevinu), document windows (kadaan, Fredy), `style=none`, XDG, multi-colour gradients
  and per-edge colours.
- Not taken: adaptive colours by screen capture (spoulin/AutoJankyBorders, wiggly-sheets;
  disabled here), installers, Homebrew and CI changes of other forks, CoreAnimation or
  strip-window rewrites as a whole (moritzketzer, dawidvdh, erics118; too large for the
  gain, see the memory item), double borders, background blur and HDR (out of scope for
  now), yabai/AeroSpace hacks that need a modified window manager config, and
  `force_square`/`square_apps` (covered by `corner_fill` and app rules).
