---
name: omacraft
description: How the OmaCraft suite is built since the 2026-12-16 consolidation — one repo (~/Work/omacraft) holding the Qt hub app, every omacraft.* Omarchy shell plugin in plugins/<id>/, REKTify (security: audits, firewall, IDS with Suricata + sentinel, privacy/Tor, nmap presets), Key Lights (Alienware lighting service), root helpers and packaging. Use whenever working on OmaCraft or any of its components — a page, a plugin (bar, dock, burn, studio/hyprskin, lock, omascii, rofioma, wallpicker, folders, animations, hyprvyzr, hyprcraft, rektify icon), REKTify, the lighting service, the helpers, the package, or the tests — and when someone mentions a project that was absorbed into it (hyprsec, skll-studio, omacraft-burn, skll-agentdock, omascii, alienflare).
---

# OmaCraft: one repo, many components

OmaCraft is an all-in-one suite for Omarchy 4 (Arch + Hyprland + the Quickshell
`omarchy-shell`): one Qt window (`omacraft`) that installs, switches on/off and
configures a set of components, each of which can be used on its own. Since
2026-12-16 **every component's code lives in this repository**; nothing is
synced in from another project.

The code is the source of truth. If something named here is gone, trust
`git log` and the tree, and tell the user this skill is stale.

## Where things are

| Path | What |
|---|---|
| `src/` | The app: C++20 + Qt 6 Quick. `main.cpp` (window + CLI verbs), one `*Page.qml` per sidebar page, the C++ behind each |
| `src/rektify/` | REKTify, the security section (its own `rk_*` C++ and QML; see `references/rektify.md`) |
| `plugins/<id>/` | Every shell plugin, folder name == manifest id, all `omacraft.*` (see `references/components.md`) |
| `packaging/helpers/` | Root helpers run through pkexec + polkit (bootsplash, iso, screensaver, `rektify/`) and their `.policy` files |
| `packaging/systemd/`, `packaging/udev/` | `omacraft-lights.service`, `omacraft-rektify-watch.service` (user), `omacraft-ids.service` (system), the lighting udev rule |
| `packaging/wazuh/` | The Wazuh docker kit (GPL-2.0, its LICENSE kept), deployed by `bin/omacraft-wazuh` |
| `packaging/aur/PKGBUILD` | The package; `bin/stage DEST` lays out `/usr` for it and for `bin/install` |
| `tests/` | One test binary (`tests/main.cpp` runs every suite) + `rektify_helper_tests.sh` + `hyprskin_palette_test.py` |
| `docs/` | The GitHub Pages site; regenerate with `node docs/tools/build.mjs` after a commit (it reads HEAD) |

## Daily commands

```sh
bin/build                 # qmake6 + make → build/omacraft
bin/test                  # all C++ suites, Python palette test, helper shell tests; rc 0 = green
bin/install               # stage + install to /usr (needs a password): helpers, policies, units, plugins
build/omacraft rektify ids                 # open a page (and tab) directly
QT_QPA_PLATFORM=offscreen OMACRAFT_SCREENSHOT=/tmp/x.png OMACRAFT_SCREENSHOT_SIZE=1500x1100 \
  OMACRAFT_SCREENSHOT_DELAY=6000 build/omacraft rektify privacy      # look at a page headlessly
```

Read `bin/test`'s exit code and tail; a suite that fails to *compile* prints
no `Totals` line. Redirect long runs to a file and grep `^FAIL|Totals|error:`.

## How a component is switched on

`src/plugins.cpp` has the definition list (id, name, what it needs). Turning one
on links `~/.config/omarchy/plugins/<id>` to its source and adds it to
`shell.json`. The source is, in order: an entry in `sources.json`, then
`plugins/<id>` next to a checkout build (`OMACRAFT_DEV_PLUGINS_DIR` overrides),
then the packaged `/usr/share/omacraft/plugins/<id>`. On this machine every
`omacraft.*` link points into `~/Work/omacraft/plugins/`, so editing a plugin
here edits the live one.

**Never restart the shell or summon overlays yourself** — the user works in
that session. QML changes to a `keepLoaded` plugin need it: hand them
`! omarchy restart shell`.

## Rules that bite

- **Plugin ids:** folder == `manifest.json` id == `omacraft.<name>`; `bin/release` refuses otherwise. `omabar16` was renamed `omacraft.bar`: `src/barmigration.cpp` rewrites old `shell.json` ids once (backup `shell.json.bak.omacraft-bar`). Keep the legacy names that are *data formats*: the `{omabar16: 1, …}` export marker, hyprskin's `omabar16-base.json` state file and `BAR_IDS`, the `skll-studio-omabar16` hook name, `~/.config/alienflare/state.json`, `~/.local/state/skll-agentdock/` — renaming those loses users' data.
- **Root:** the window never runs as root. Root work = one helper via pkexec, a polkit action naming its exact path, every argument checked against a fixed list in C++ *and* again in the helper, config text fixed inside the helper. New root verbs: add to the helper (with refusal tests in `tests/rektify_helper_tests.sh`), then to an allowlist like `Backend::systemTaskAllowed`.
- **System changes are reversible:** helpers journal with `backup_file`/`install_file`, and every task has an undo. Nothing is deleted: move aside, keep `.bak`.
- **Commands:** argv arrays only (`QProcess::start(prog, args)`), never a shell with untrusted text. Network-sourced text (alerts, scan output) is display-only.
- **Hyprland config is Lua** (`hl.*`), validated with `Hyprland --verify-config`. Shell-watched files (`shell.json`, `omarchy-menu.jsonc`) are edited in place, our keys only, atomically.
- **moc traps:** a raw string with an unusual delimiter or `&#xa;` in a test file makes moc drop the whole test class → "undefined reference to vtable". Use ordinary string literals in tests.
- **QML errors offscreen are silent** unless `QT_FORCE_STDERR_LOGGING=1`. A `"` inside a JS string in QML breaks the whole view (the host test `rektifyHostGivesTheViewItsOwnContext` catches it).
- **Theme:** read colours from the theme objects (`theme.*`, REKTify's `Style.*`), never hard-code new ones.

## Working on a component

1. `git status` first — the user often has uncommitted work (VERSION, PKGBUILD…). Don't sweep it into your commit without looking.
2. Read the component's section in `references/components.md` (or `references/rektify.md`).
3. TDD: the test suites are fast; add the failing test to the matching `tests/*_tests.cpp`, watch it fail, then implement.
4. `bin/build && bin/test`, then look at the page offscreen.
5. Commit on `dev-build` with the Co-Authored-By trailer; push only when asked.
6. Say what was verified live and what only offscreen.

## What isn't in the repo

- **HyprCraft** (`~/Projects/HyprCraft`, the Dotfile Generator web app) and **hyprvyze** (`~/hyprstack.io/hyprvyze`) are still their own projects. Their builds write into their own plugin folders; `plugins/omacraft.hyprcraft` and `plugins/omacraft.hyprvyzr` are OmaCraft's copies. After rebuilding HyprCraft's app, copy its `omarchy-plugin/app/` into `plugins/omacraft.hyprcraft/app/`.
- The absorbed projects are archived, unchanged, in `~/Archive/omacraft-absorbed-2026-12-16/` (README there maps each to its new home). Don't edit them.
- Suricata, Tor and friends are optional dependencies, installed from the page that needs them.

## References

- `references/components.md` — every component: page, plugin folder, C++ behind it, CLI verb, service, gotchas.
- `references/rektify.md` — REKTify: architecture, helper verbs, IDS, privacy, presets, suggestions, tests.
