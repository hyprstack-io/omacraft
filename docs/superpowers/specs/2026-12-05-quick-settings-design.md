# Quick Settings: a bar dropdown for Hyprland, OmaCraft, wallpapers, plugins and themes

Status: design, awaiting approval · 2026-12-05

## Why

Opening the full OmaCraft window to change one gap size, flip a plugin on, or
swap a wallpaper is too heavy for something done many times a day. skll wants
a quick-settings dropdown that hangs off the bar, puts Hyprland's own options
first (as a GUI instead of hand-editing Lua), then OmaCraft's customisations,
then browsable wallpapers, Omarchy plugins and Omarchy themes, with previews
and results that keep loading as you scroll instead of page buttons. Things
that don't fit a dropdown, or don't belong in a quick menu, pop out into their
own window.

## Goals

1. **A standalone feature that can be switched on or off.** "Quick Settings"
   is its own OmaCraft feature, with its own on/off switch, independent of
   every other plugin. When it's off, its bar icon is gone and `omacraft quick`
   does nothing but say it's off.
2. **A bar icon the user can choose to place** on omabar16, like every other
   `omacraft.*` widget. Placing it is optional and done the usual way (Bar page
   / `shell.json`).
3. **A dropdown under that icon** with five tabs, in this order:
   1. **Hyprland** (the tab it opens on)
   2. **OmaCraft**
   3. **Wallpapers**
   4. **Plugins** (Omarchy plugin catalogue)
   5. **Themes** (Omarchy theme catalogue)
4. **As many settings as possible.** Hyprland: every option Hyprland itself
   describes (~400 on 0.57). OmaCraft: every customisation that is a single
   switch, slider or choice.
5. **Lazy loading + infinite scroll** for Wallpapers, Plugins and Themes:
   thumbnails load only when near the viewport, and the next page of results
   is fetched automatically as the user nears the end. No page buttons.
6. **Pop-outs** for content that doesn't fit: the full Hyprland option list,
   plugin/theme details, and any whole tab.

## Non-goals

- Not a replacement for OmaCraft's pages. Anything multi-step (editors,
  previews on a stage, builders, key capture) stays on its page, reached by an
  "Open in OmaCraft ›" link.
- No new background daemon or service. No shell restart to use it.
- Does not edit the user's own Hyprland files (`looknfeel.lua`, `input.lua`…)
  or other tools' files (`modarchy.lua`, `omasettings.lua`).
- Not keybinds, monitors, window rules or animations curves. Those have, or
  will have, their own pages.

## Anti-goals (would be a failure even if it "works")

- A setting that appears to change, then silently reverts on the next reload
  because another file wins.
- A fifth writer fighting the four that exist.
- A dropdown that steals the keyboard, won't close, or lingers after focus
  leaves.
- Visible pagination, or a scroll that stalls/janks while images decode.
- Ever leaving `hyprland.lua` or any watched file unparsable.

## Constraints (from the project)

- **Approach A, as chosen:** the dropdown is an OmaCraft window, not shell
  QML. It runs in OmaCraft's process and QML engine, so it uses OmaCraft's
  existing backends directly: `HyprSettings`, `Plugins`, `Marketplace`,
  `Wallpaper`, `Animations`, `Burn`, `EdgeTab`, `ThemeSync`, `CursorIcons`,
  etc. (all registered in `src/main.cpp`).
- One OmaCraft process at a time: a second `omacraft …` already hands its
  arguments to the running one (`EdgeTab::passToRunning`). `omacraft quick`
  rides on that.
- Layer-shell windows are already done with LayerShellQt (`EdgeTab`).
- Hyprland is configured in Lua (0.57.2). `hyprland.lua` is a list of
  `require`s. Settings come from `looknfeel.lua`, `input.lua`, `omaset.lua`,
  `modarchy.lua` (loaded late, wins) and `omasettings.lua` (third-party
  OmaSettings plugin, loaded **last**, wins over everything).
- House rules: argv-only process calls, atomic writes with backups, theme
  colours from `colors.toml` live, WCAG AA in light and dark themes, keyboard
  reachable, offscreen-testable.

## Approaches considered

| | Approach | Trade-off |
|---|---|---|
| **A (chosen)** | Dropdown is an OmaCraft layer-shell window, opened by a tiny bar widget | Reuses every backend and the market's URL safety checks; one writer. First open is slower if OmaCraft isn't running yet. |
| B | Dropdown is shell QML calling `omacraft` CLI per action | Opens instantly, but each slider move spawns a Qt+WebEngine process; market fetching and validation would be rewritten. |
| C | Shell QML + a new resident helper | Fast, but a new service and another config writer. |

skll picked **A**.

## Design

### 1. The pieces

```
omabar16 ──[icon click]──► plugins/quicksettings/BarWidget.qml
                              execDetached(["omacraft","quick","--at",x,y,w,h,"--screen",name])
                                    │ (EdgeTab socket hands it to the running OmaCraft,
                                    │  or starts one with the main window hidden)
                                    ▼
OmaCraft process ── QuickSettings (C++) ── QuickWindow.qml (layer-shell dropdown)
                                         └ PopOutWindow.qml (normal xdg window)
                     uses: HyprOptions (new), HyprSettings, Plugins, Marketplace,
                           Wallpaper, Animations, Burn, ThemeSync, EdgeTab, …
```

New code:

- `plugins/quicksettings/` → shell plugin `omacraft.quicksettings`
  (`kinds: ["bar-widget"]`, `allowMultiple: false`, `defaultSection: "right"`),
  `BarWidget.qml` only: a `BarIconButton`. Left click toggles the dropdown,
  right click opens OmaCraft's Quick Settings section. It
  reads `~/.config/omacraft/quick-settings.json` (`FileView`, watched) and
  hides itself (`visible:false`, zero width) when `enabled` is false. Added to
  `bin/sync-plugins`' list and staged like `folders`.
- `src/quicksettings.{h,cpp}`: feature state (enabled, last tab, pinned
  pop-outs, dropdown size), anchoring math, the open/close/toggle protocol,
  `--at` argument parsing and validation (ints, clamped to the screen).
- `src/hyproptions.{h,cpp}`: the Hyprland option catalogue and the new
  writer (section 3).
- QML: `QuickWindow.qml`, `QuickTabs.qml`, `QuickHyprland.qml`,
  `QuickOmaCraft.qml`, `QuickWallpapers.qml`, `QuickMarket.qml` (Plugins and
  Themes share it), `PopOutWindow.qml`, `HyprOptionRow.qml`,
  `InfiniteGrid.qml` (shared lazy/infinite list).

### 2. Feature switch and lifecycle

- State file `~/.config/omacraft/quick-settings.json`:
  `{ "enabled": true, "tab": "hyprland", "width": 460, "height": 640,
  "preload": false }`. Written atomically.
- **On/off** lives in two places: a row on OmaCraft's Plugin Suite page
  (`PluginsPage.qml`, next to the edge-tab options), and the Quick Settings
  card itself. Turning it **on** also enables the `omacraft.quicksettings`
  plugin through `Plugins::setEnabled` (which lists it in `shell.json`
  without putting it on the bar). An "Add to bar" button uses the existing
  Bar page mechanism. Turning it **off** sets `enabled:false` (the widget
  hides itself at once through its watched file) and disables the plugin.
- `omacraft quick [--at X Y W H] [--screen NAME] [--tab TAB]`
  - Running OmaCraft: toggles the dropdown (open → close, closed → open at
    the anchor).
  - Not running: starts OmaCraft **with its main window not shown** (only
    the dropdown; the edge tab keeps running as usual), so OmaCraft is resident
    afterwards and later opens are instant.
  - `preload: true` (off by default) adds an `exec-once`-equivalent line in
    `hypr/omacraft_quick.lua` to start `omacraft --background` at login.
  - **Lines in `hyprland.lua`:** on the first enable, both
    `pcall(require, "hypr.omacraft_hyprland")` (after omaset) and
    `pcall(require, "hypr.omacraft_quick")` (with the other `omacraft_*`
    lines, holding the pop-out float rule and, when on, preload) are inserted
    in **one** edit: one backup, one `--verify-config`, one replace.
    `pcall` means an empty or missing module is harmless.
  - **Backend instances:** the dropdown gets its **own** `Wallpaper` and
    `Marketplace` objects so browsing there never resets the main window's
    open Wallpaper or Market page. Persistent state they both write
    (favourites, market cache, installed lists) is re-read on change, so
    both stay in step. `HyprSettings`, `Plugins` and the single-value
    backends are shared, because they hold no browse state.
  - Feature off: prints "Quick Settings is off" and exits 1.

### 3. Hyprland tab (first tab)

**Catalogue.** Built at open from three sources, merged by option key:

1. `hyprctl descriptions -j`: name, description, default, **current** value
   (~407 options on 0.57.2). This is the authority on which options exist.
2. `/usr/share/hypr/stubs/hl.meta.lua` `HL.ConfigOpt.*` classes: the Lua
   type of each field (integer, number, boolean, string, colour, gap), used
   to choose the control and to validate.
3. A curated overlay shipped in OmaCraft, `src/data/hypr-options.json`:
   friendly label, group, range/step/suffix, enum choices (e.g.
   `general.layout`: dwindle/master/scrolling), and a `quick: true` flag for
   the ~30–40 options shown up front.
   Options in 1 with no overlay entry still appear, labelled from their key,
   with the control chosen from the type. That's how "every option" is
   reached without hand-curating 400.

If `hyprctl` isn't reachable (not under Hyprland, tests), the catalogue
falls back to stubs + overlay with no live values, and the tab says so.

**Dropdown layout:** a search box at the top (searches all options, key +
label + description), then the `quick` options in collapsible groups (Gaps &
borders, Rounding & opacity, Blur, Shadow, Input & touchpad, Layout, Misc).
Each row = label, control (slider/switch/choice/colour/gap), a reset-to-
default button, and a status badge. At the bottom: **"All options ⤢"**
pops out the full catalogue grouped by Hyprland section (general, decoration,
input, gestures, group, misc, binds, xwayland, render, cursor…).

**Writing, with one rule: never create a value that silently loses.**

- Options **omaset owns** are written through omaset's files, exactly as
  the Hyprland page does today, so omaset, OmaCraft's page and Quick Settings
  always agree. "Owned" = in `HyprSettings::options()` **or** already
  present in `~/.config/hypr/omaset.json` at write time (it holds
  `general.layout`, `input.*`, `input.touchpad.*`, `cursor.hide_on_key_press`
  and others beyond the fixed 25). `HyprSettings` gains a generic
  `setOmasetValue(key, value)` for the latter, using its existing
  read-merge-write path, so omaset's own keys are never shadowed.
- Every **other** option is written to `~/.config/omacraft/hyprland.json`
  (source of truth) and rendered to `~/.config/hypr/omacraft_hyprland.lua`
  (generated, `-- Generated by OmaCraft Quick Settings`), using
  `HyprSettings::luaTable`/`luaValue` for the Lua. `hyprland.lua` gets one
  line, inserted once, right after `require("hypr.omaset")`, in the same
  style as the others:
  `-- Hyprland options set in OmaCraft Quick Settings.` +
  `pcall(require, "hypr.omacraft_hyprland")`. Insertion is idempotent, backed
  up (`hyprland.lua.before-quick-<epoch>`), and the result is checked with
  `Hyprland --verify-config -c` before it replaces the original. On failure
  nothing is replaced.
- Each change is applied live immediately (`hyprctl eval` with an
  `hl.config{…}` statement built from validated values, as `HyprSettings`
  does), then the value is re-read (`hyprctl getoption`) to confirm.
- **Override badges.** Two checks. (a) Live: after applying, if the re-read
  value differs from what was set, the row shows "Didn't take (now X)".
  (b) On reload: `hyprland.lua` is parsed for every `require`/`pcall(require…)`
  that comes **after** the Quick Settings line (`default.hypr.toggles` and
  what it pulls in, `burn_my_windows`, `modarchy`, the `omacraft_*` files,
  `omasettings`…). Each module resolvable to a file under `~/.config/hypr/`
  or `$OMARCHY_PATH` is scanned for the same key (table form
  `hl.config{…}` and dotted assignments). A hit shows "Overridden by
  <module> (value)" with "Open that file/tool". OmaCraft does **not** edit
  those files. The existing Modarchy parse (`HyprSettings::modarchy`) is
  generalised into this scanner. A scan that can't parse a file says
  "may be overridden by <module>" rather than staying silent.
- **Where the line goes:** right after `require("hypr.omaset")`, as above.
  Loading last would fight OmaSettings, Modarchy and Omarchy's toggles.
- Reset-to-default removes the key from `hyprland.json` (or omaset), rewrites
  the Lua, and applies Hyprland's default live.
- Validation: the key must exist in the catalogue (allowlist), the value
  must match its type and overlay range, colours must be `rgba(...)`/hex,
  strings for enum options must be one of the choices. Free-text string
  options (rare) are length-limited and emitted only through `luaValue`.

### 4. OmaCraft tab

One section per installed `omacraft.*` feature, each headed by its on/off
switch (`Plugins::setEnabled`). Under the switch, only controls that are a
single switch/slider/choice. Everything else is an "Open in OmaCraft ›"
link to `omacraft <page> <tab>`. Starting set (the builder completes it by
walking each backend's `Q_INVOKABLE`s with that rule):

- **Animations:** preset choice, speed slider.
- **Burn My Windows:** on/off, open effect, close effect, duration.
- **Wallpaper / Studio:** next wallpaper, auto-change on/off + interval,
  colour scheme choice, follow-wallpaper colours on/off.
- **Theme sync:** OmaCraft follows wallpaper on/off.
- **Side Dock:** show/hide, side.
- **Cursors:** size slider.
- **Edge tab:** opacity, show icon/title.
- **Screensaver:** on/off, idle timeout.
- **Key Lights:** brightness, on/off (only when the keyboard is present).
- **Quick Settings itself:** default tab, dropdown size, preload at login.

### 5. Wallpapers, Plugins, Themes (lazy + infinite)

A shared `InfiniteGrid.qml` (`GridView`) takes a model, `hasMore`, `loading`
and a `fetchMore()` callback:

- Calls `fetchMore()` when `contentY + height > contentHeight - 1.5×height`
  and `hasMore && !loading`. A footer shows a spinner while loading, "That's
  all" at the end, and a retry row on error.
- Delegates use `Image { asynchronous: true; cache: true; sourceSize: cell ×
  devicePixelRatio }` with a themed shimmer placeholder until `status ===
  Ready`. `cacheBuffer` about one screen so only near-viewport images load.
- Changing search/filter clears the model and restarts from page 0. Scroll
  position is kept per tab while the dropdown is open.

Sources:

- **Wallpapers:** sub-tabs Library, Favorites, Wallhaven. Library →
  `Wallpaper::localSearch`/`loadMoreLocal`; Wallhaven →
  `Wallpaper::search`/`loadMore` (the saved-search trap in the memory notes
  applies: never search before the saved search has loaded). Click applies,
  star favourites, right-click shows a large preview pop-out.
- **Plugins / Themes:** `Marketplace::load(kind)` then
  `Marketplace::browse(kind, query, category, sort, filter, page)`. Pages
  are appended to a `ListModel`. `hasMore = page < pages`. Cards show
  preview image (theme screenshot / plugin icon), name, author, stars, and
  install/enable/apply buttons wired to the existing `Marketplace`
  invokables. Clicking a card opens a details pop-out (description, images,
  repository link via `openRepository`). Marketplace's existing rules (https
  GitHub only, image hosts allowlisted) are untouched.

### 6. Windows

- **Dropdown (`QuickWindow`):** LayerShellQt surface, layer `top`, anchored
  top-left with margins computed from the icon's rect passed by `--at`
  (centred under the icon, clamped inside the screen; flips above when the
  bar is at the bottom). Keyboard interactivity `on-demand`. Closes on Esc,
  on the icon being clicked again, and on focus leaving (window
  deactivated). Default 460×640 logical px.
- **Pop-out (`PopOutWindow`):** an ordinary window (`app_id`
  `omacraft-quick`), resizable, remembers its size, hosts the same tab or
  detail component. A float rule for that `app_id` is written into
  `hypr/omacraft_quick.lua` so it opens floating and centred. The dropdown
  stays open or closes per the user's click; pop-outs survive it.
- Look: house style. 2 px accent→accent-2 gradient border, JetBrains Mono,
  Nerd Font tab glyphs, colours from `Theme`. Keys: Ctrl+1…5 tabs, `/`
  search, Esc close, `?` shortcut overlay, full focus rings.

### 7. States to handle

Feature off · OmaCraft cold-starting (preloader cube) · Hyprland
unreachable · option overridden · write/verify failed (message bar, nothing
replaced) · offline / catalogue fetch failed (cached copy + retry) · empty
search · end of results · plugin not installed (OmaCraft tab section shows
"Install" instead of controls).

### 8. Testing

- Qt Test (`tests/`): catalogue merge (descriptions JSON fixture + stub
  excerpt + overlay), value validation, Lua render, `hyprland.lua`
  require-insertion (idempotent, preserves the file, respects existing
  backups), override detection from fixture `modarchy.lua`/`omasettings.lua`,
  `--at` parsing/clamping, infinite-paging model logic with a fake source.
  All with a temp `HOME` and `runCommands=false`.
- Offscreen screenshots of every tab via `OMACRAFT_SCREENSHOT=… omacraft
  quick --tab <t>`, at 1× and 2×, light and dark theme.
- Not testable in the sandbox, so handed to skll: layer-shell anchoring
  under the real icon, focus-loss close, the shell widget, live `hyprctl`
  apply.

## Calls made in this design (skll may overrule)

- New Hyprland values go in an OmaCraft-owned `omacraft_hyprland.lua` loaded
  right after omaset. Values set by Modarchy or OmaSettings win, and the UI
  says so instead of fighting them.
- omaset-owned options keep going through omaset's files.
- OmaCraft starts hidden (resident) on the first `omacraft quick`. Preload at
  login is opt-in.
- Right-click on the bar icon opens the OmaCraft Quick Settings section.
- The ~30–40 "quick" Hyprland options and their grouping are curated in
  `hypr-options.json`.

## Left to the builder

- Exact curated option list, labels and ranges.
- The final OmaCraft-tab control list, using the single-control rule.
- Visual details within the house style. Show skll 2–3 directions for the
  dropdown's look before polishing.
- Shimmer/placeholder art, empty-state copy, icons.
