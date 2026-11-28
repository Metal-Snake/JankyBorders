# Fork check

Last check: none yet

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

As of 2026-11-28 (setup, nothing reviewed yet):

- `scripts/fork-heads.tsv` holds the heads of 153 branches in 110 repositories, so
  `changed` only shows what moved after 2026-11-28.
- Upstream `main` is still `a7297ca` (v1.9.0, 2026-05-14). Since the audit of
  2026-09-01, `upstream` lists 4 pull requests (#196, #210, #211, #212) and 8 issues.
- `ahead` lists 77 branches with commits of their own; the most recent and largest:
  noomz (Mission Control, AeroSpace ghost borders, zero corner radius, focus fade),
  TYZRPVX, wiggly-sheets, FrankiNarvaez (based on qeesung), spoulin/AutoJankyBorders
  (adaptive colours, menu bar app), izbushka (active-only focus, macOS 27 Mission
  Control), chixing, thalesmello, michaellee4, moritzketzer, andrewcincotta, erics118.
  The first check reviews these.

## Decided

Nothing yet.
