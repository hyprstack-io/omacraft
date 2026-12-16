# OmaCraft suite consolidation + REKTify network defence

Date: 2026-12-16 · Status: approved in conversation

## Intent

OmaCraft becomes one self-contained suite. Every component it manages lives
in its own folder inside the OmaCraft repo and the installed app, carries an
`omacraft.*` identifier, and can still be switched on and off on its own. No
component depends on a project folder outside OmaCraft, so nothing needs to
be synced in from elsewhere. On top of that, REKTify (now OmaCraft's own
code) gains network-defence features.

## Goals

1. `plugins/omacraft.<name>/` is the one home of each shell component's code
   (folder name = manifest id). `bin/sync-plugins` and `bin/sync-rektify` go.
2. `omabar16` is renamed `omacraft.bar`, with a one-time migration of the
   user's shell.json, its data folder and IPC callers, backed up first.
3. REKTify's code (C++/QML, root helper, checks, link scanner, Wazuh kit) and
   the AlienFlare copies become OmaCraft's own. The REKTify root helper moves
   to `/usr/lib/omacraft/rektify/` under OmaCraft's polkit policy; the
   separate `rektify` package is no longer needed.
4. Outside project folders whose code now lives in OmaCraft are archived
   into one folder, `~/Archive/omacraft-absorbed-2026-12-16/`, after any
   uncommitted work in them is committed. Projects with parts that are not
   OmaCraft (HyprCraft's web app, the hyprstack.io site) keep those parts;
   only their plugin folder is archived.
5. A project skill (`.claude/skills/omacraft/`) documents the suite.
6. REKTify features: placeholder best-practice suggestions in the Rule builder
   and per-app App isolation; an IDS (Suricata when installed, with an install
   button when not, plus a built-in sentinel) with real-time critical alerts;
   more scan/audit presets and a connection health check; a Privacy guide for
   Tor, proxychains4, torsocks, MAC randomization and leak checks.

## Non-goals / anti-goals

- Compiling shell plugins into the binary: omarchy-shell loads plugins as
  files from `~/.config/omarchy/plugins/`, so they ship as folders and are
  linked there when switched on.
- Anything applied without the user's action. Suggestions are placeholder
  text only; root changes are previewed, journalled and undoable.
- Third-party plugins (`io.github.*` etc.) are not touched or renamed.

## Approaches considered

- **Bake into the binary (qrc) and extract at runtime**: rejected, the shell
  can't load from qrc, so it means copies on every launch.
- **Move whole outside projects into the repo**: rejected for mixed
  projects (web apps, sites) that aren't OmaCraft.
- **Chosen: per-component folders in `plugins/`**, installed to
  `/usr/share/omacraft/plugins/<id>/`, linked into the shell's plugin folder
  when switched on (dev builds link the repo folder). This is the mechanism
  OmaCraft already has (`Plugins::sourcePath`, `bin/stage`); it just stops
  pointing outside the repo.

For the IDS: Suricata (AUR only, so the user installs it in a terminal REKTify
opens) **and** a built-in sentinel that needs no root, both feeding one user
service (`omacraft rektify-watch`) that raises critical notifications whether
or not the window is open.

## Decisions (builder's calls, marked)

- Archive location `~/Archive/omacraft-absorbed-2026-12-16/` (call).
- Old plugin data folder `~/.config/omarchy/omabar16` moves to
  `~/.config/omarchy/omacraft.bar` with a compatibility symlink left behind
  (call).
- Suricata runs as `omacraft-ids.service` with REKTify's own minimal config;
  its eve.json is readable by the user's group only (call).
- MAC randomization defaults to `stable` (per-network) rather than `random`
  so captive portals don't re-prompt (call).
