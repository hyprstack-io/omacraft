# OmaCraft components

One row per component: where its code is, what drives it, and what to watch.
Sidebar page ids are what `omacraft <page> [tab]` opens.

## Shell plugins (`plugins/<id>/`, switched on from the app)

| Plugin id | Page (`omacraft <id>`) | Code in OmaCraft | Notes |
|---|---|---|---|
| `omacraft.bar` | Main Bar (`bar`) | `src/bar.*`, `BarPage.qml`, `Bar*Tab.qml`, `BarStyle.js`, `src/data/bar-extras.json` | Formerly omabar16. Migration in `src/barmigration.cpp`. Bar presets/themes shared with Studio |
| `omacraft.agentdock` | Side Dock (`dock`) | `DockPage.qml` | State stays in `~/.local/state/skll-agentdock/`, layer namespace `skll-agentdock` |
| `omacraft.studio` | Wallpapers / App Launcher (`wallpaper`, `launcher`) | `plugins/omacraft.studio/bin/hyprskin` (Python palette engine, 11 schemes) | `tests/hyprskin_palette_test.py`. The launcher + hub QML |
| `omacraft.animations` | Windows/Borders (`animations`) | `AnimationsPage.qml` | Live path used to be a real folder; archived copy in `~/Archive/.../live-config/` |
| `omacraft.burn` | Burn My Windows FX (`effects`) | `plugins/omacraft.burn/` | Window open/close effects |
| `omacraft.omascii` | Boot Splash (`ascii`) | `AsciiPage.qml`, helper `packaging/helpers/omacraft-bootsplash` | `~/.local/bin/omascii` → `plugins/omacraft.omascii/bin/omascii` |
| `omacraft.lock` | Lock/Login (`lock`) | `src/locklogon.*`, `LockLogonPage.qml`, `packaging/login/` | `Service.qml` must track Omarchy's own (`/usr/share/omarchy/shell/plugins/lock/Service.qml`); our lines marked `omacraft:` |
| `omacraft.rofioma` | ROFIoma (`rofioma`) | `RofiomaPage.qml` | rofi/swaync popups |
| `omacraft.wallpicker` | (from Wallpapers) | `plugins/omacraft.wallpicker/` | Wallpaper picker overlay; transitions share `TransitionMask.qml` |
| `omacraft.folders` | (Main Bar → folders tab) | `plugins/omacraft.folders/` | Folder trays on the bar |
| `omacraft.hyprvyzr` | HyprVyzr (`hyprvyzr`) | `src/hyprvyzr.*`, `HyprvyzrPage.qml` | Kasm workspaces. Upstream project still at `~/hyprstack.io/hyprvyze` |
| `omacraft.hyprcraft` | Dotfile Generator (`hyprcraft`) | `plugins/omacraft.hyprcraft/` (+ built web app in `app/`) | Web app is its own project, `~/Projects/HyprCraft` |
| `omacraft.rektify` | (REKTify bar icon) | `plugins/omacraft.rektify/` | Click runs `omacraft rektify` |

## App-only components

| Component | Page | Code | Runs as |
|---|---|---|---|
| REKTify | `rektify` (+ `rektify-setup`) | `src/rektify/`, `src/rektifyhost.*` | See `rektify.md` |
| Key Lights (Alienware x15) | `lights` (shown only on Alienware) | `src/{driver,device,chassis,lights,effects,scene,store,layout,palette}.*`, `LightsView/KeyboardView/LightsPage.qml` | `omacraft lights-daemon` as user unit `omacraft-lights.service`; udev rule `60-omacraft-lights.rules` gives the seat user the hidraw nodes (uaccess). Scene file `~/.config/alienflare/state.json`. Starting it disables an old `alienflare.service` |
| Screensaver | `saver` | helper `omacraft-screensaver` | |
| ISOma Builder | `iso` | helper `omacraft-iso` | |
| Cursors/Icons | `cursors` | `CursorsIconsPage.qml` | |
| Omarchy Themes / Plugins market | `themes`, `market` | | |
| OmaDamn dashboard | `omacraft omadamn` (terminal) | `src/omadamn/` | Read-only TUI |

## CLI verbs (`src/main.cpp`, before the window starts)

`--version`, `lights-daemon`, `rektify-watch`, `omadamn`, `--sync-colors`,
`gnome-look …`, `icons import …`, `pick`, `kasm-view …`, and
`<page> [tab]` to open the window on a page.

## Packaging map (`bin/stage`)

- `/usr/bin/omacraft`, `/usr/bin/omacraft-wazuh`
- `/usr/share/omacraft/plugins/<id>` — every plugin folder
- `/usr/lib/omacraft/<helper>` + `/usr/share/polkit-1/actions/io.github.sk33m.omacraft.*.policy`
- `/usr/lib/omacraft/rektify/` — `rektify-helper`, `lib.sh`, `checks/`, `scanner/`, `ids/suricata.yaml`
- `/usr/share/omacraft/wazuh/` — the Wazuh kit
- `/usr/lib/systemd/user/omacraft-{lights,rektify-watch}.service`, `/usr/lib/systemd/system/omacraft-ids.service`
- `/usr/lib/udev/rules.d/60-omacraft-lights.rules`

After changing any helper, policy or unit, the user must run `bin/install`
(or reinstall the package) for the live system to see it.
