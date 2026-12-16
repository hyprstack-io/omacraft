<!-- site:skip -->
<p align="center"><a href="https://hyprstack-io.github.io/omacraft/"><img src="docs/assets/readme-title.svg" alt="OMACRAFT" width="100%"></a></p>
<p align="center"><b>Omarchy UI/UX Tweakz Suite</b><br>
<a href="https://hyprstack-io.github.io/omacraft/"><b>Try it in your browser</b></a>: wallpaper theming, all 47 window transitions, the 35 Burn My Windows effects, and the boot splash designer with every FIGlet and TheDraw font</p>
<!-- /site:skip -->

# OmaCraft

One app for the HyprStack.io Omarchy plugins. It installs, enables and places each
one in the Omarchy shell, and holds all of their settings, beside the
Launcher launcher's styles, the Dotfile Generator configurator and OmaBuilds, the
hyprbuildz ISO builder.

| Page | What it covers | Where it comes from |
| --- | --- | --- |
| Plugin Suite | The landing page, under OmaCraft's name in animated TheDraw block art: every plugin as a module to install, switch on or off and open, run from OmaCraft rather than from icons on the bar (*Move into OmaCraft* takes any that are still there off it); an inspector for the picked one's code location and removal; the built-in tools | `shell.json` (`plugins[]`, `disabledPlugins[]`), `omarchy bar use|reset` |
| Wallpapers | Browse wallhaven.cc (search, filters, API key), your downloaded library (right-click a wallpaper to delete it), your own folders, and ♥ favourites; set one with or without its colours; build the Omarchy theme from the wallpaper with an image-led scheme (Material, matugen, Fidelity, wallbash, pywal, flavours; the real `matugen`, `wal` and `flavours` when installed) or a harmony (Complementary, Triadic, Duotone, Neon, Classic), mode, style, contrast up to 9:1, the accent (the stand-out, main, most vivid, second or complementary colour of the image, or any palette colour), which parts follow, fit and auto-change | `omacraft.studio` (its `hyprskin` command) |
| Window Transitions | A live stage that plays the preset in use (or the one under the pointer) the way Hyprland would: a window opening, a workspace switch, the window closing, in its border, with the preset's own durations, curves and styles at your speed. **Presets** (each tile draws its curve and plays on hover), **Motion** (window and workspace shapes, each playing, and the speed), **Borders** (gradient borders, spinning or not) and **Lua** (what each preset writes); your own presets | `omacraft.animations` (its `omarchy-animations` script) |
| Burn My Windows | Window open and close effects after the GNOME extension of the same name: 27 of its effects plus two of our own, each tile playing the real shader; closing and opening lists picked at random, speed, intensity, colour, windows to leave alone, and the SUPER+W / SUPER+Q keys | `omacraft.burn` (its `effects.json` and shaders) |
| Side Dock | A live stage with the dock drawn on its edge, magnifying under the pointer, and a peek at the agents panel. **Looks**: whole looks to hover and apply, every shape choice drawn, colours as swatches, magnify; **Items**: apps, commands, spacers and dividers, dragged into order, with the picked one's details; **Agents**: a card per agent with its tab switch, edited beside them; **Placement**: edge, monitor, gap, icon size, opacity, panel width, reserved space, start folder | `omacraft.agentdock` |
| Main Bar | All of omacraft.bar, edited in the app, with no customizer overlay. A live stage shows the bar on its screen edge; hovering any tile previews it there, and its widgets can be dragged along it. **Themes**: complete themes (originals, JaKooLit, HANCORE, base16, yours) in their own colours or in the active Omarchy theme's (following every theme change), or a *look* (shape, fill, spacing) and a *colour scheme* picked separately and mixed, or shuffled; save, import, export. **Widgets**: the edge, transparency, float and padding in one strip, the three lanes with widgets dragged between them, onto the stage or in from the shelf, widgets hidden from the bar without touching their plugins (and shown again where they were, or dragged back), each widget's own icon, colours, fonts, opacity, clock format or spacer width, and preset layouts drawn as the bar they make. **Style**: every style key, shapes drawn, the palette colour by colour. **Folders**: folder trays on any bar, each opening into a row of the apps (or commands) you pick, on click or hover | `omacraft.bar`, `omacraft.folders` |
| Launcher | The launcher's layouts (live sketches in the current colours), colour schemes, how it opens (14 transitions, each with a playing demo), its speed, and gliding between layouts and colours | `omacraft.studio` (its `LauncherStyles.js`) |
| Plugin Marketplace | Browses every community plugin on plugins.omarchy.org by search, category, verification and stars, and installs, enables, updates and removes them with `omarchy plugin` | `~/.cache/omacraft/market/`; needs `omarchy` |
| Theme Marketplace | Browses the community themes on omarchy.org/themes, and installs, applies, updates and removes them with Omarchy's theme tools. Installing applies the theme, and a folder that belongs to another theme is never replaced | `~/.cache/omacraft/market/`, `~/.config/omarchy/themes/`; needs `omarchy`, `git` |
| ROFIoma | A studio for rofi-styled popups and swaync's notifications, each drawn live as rofi or swaync will draw it. **Power**: lock, logout, suspend, hibernate, reboot and shutdown after hyprdots' wlogout style 1 (or as a grid, list or pill), with each button's icon, name, command, letter and yes/no question, plus ten entrances, seven hovers and four backdrops; **Menus**: popups of your own, as lists, grids or rows of commands, each with its own effects; **Emoji & Glyphs**: hyprdots-style pickers (search, recent first, Enter copies or types it) and an in-app mapper of every emoji and Nerd Font glyph; **Keybinds**: a cheatsheet read live from Hyprland; **Notifications**: swaync's position, sizes, timeouts, entrance, hover and critical alarm effects, a drag-and-drop control-centre builder with installable widgets (from the store, from a pack file or made on the page), and handing notifications from the Omarchy shell to swaync and back; **Look**: the theme's colours or any colour from the wheel, font, corners, border and opacity. Each popup can have a key | `~/.config/omacraft/rofioma.json`, generating `~/.config/omacraft/rofioma/` (`.rasi` and `.sh` per popup), `~/.config/swaync/`, and `~/.config/hypr/omacraft_rofioma.lua`; needs `rofi`, `jq`, `wl-clipboard`, `wtype` and `swaync` |
| Boot Splash | omascii's designer: FIGlet, TheDraw, system fonts and images; layout, image, colour, palette and style options; intro effects grouped as core, more ttfx, the screensaver's own and presets of them, and omascii's originals, with a live player; your library; apply to boot | `omacraft.omascii` (its `omascii` command) |
| Screensaver | The Omarchy screensaver: its word or art (designed with omascii's FIGlet, TheDraw, system fonts or an image, Omarchy's logo, or the text as it is), Omarchy's own random effects or ones you pick from the same sets as the boot intros (ttfx, the screensaver presets, omascii's originals) with order, frame rate and rest, a live preview, on/off and the idle time. It never touches the boot screen | `~/.config/omarchy/branding/screensaver.txt`, `idle` in `shell.json`, and Screensaver's runner through a hook at `/usr/local/bin/omarchy-screensaver` (only for picked effects) |
| Lock & Logon | The screens between you and the desktop, on Lock, Idle and Login tabs. A live stage plays the real scene: drag the block around it, watch it type, fail and unlock. Layout, backing panels, the password field, clock, date, greeting, avatar and a note; colours and opacity; wallpaper, a picture, a random pick from a folder, solid or gradient with blur, brightness, contrast and saturation; transitions in and out; six ready-made looks. Idle sets when the screensaver, lock and display-off happen, on a timeline. Login draws the same design as an SDDM theme | `omacraft.lock` (`~/.config/omarchy/omacraft-lock.json`), `idle` in `shell.json`, and for the login screen `/usr/share/sddm/themes/omacraft` and `/etc/sddm.conf.d/zz-omacraft-*.conf` through a pkexec helper |
| Dotfile Generator | The full Dotfile Generator configurator, generating for Omarchy (its Lua config, an Omarchy theme, the shell's bar, launcher and notifications) or for plain Hyprland; an Omarchy bundle downloaded here can be installed from the page | Dotfile Generator's built web app |
| OmaBuilds | Everything hyprbuildz does, with the build as a stage: profile → packages → files → options → ISO → USB, each step opening the tab that sets it, the Build button and its progress. **Profile** (live installer, minimal or "this desktop", and what comes along), **Contents** (name, hostname, packages, folders, edited files), **Options** (including compression: zstd, LZ4 for a faster build, or xz for the smallest ISO), **Build log**; USB writing. A copy of this desktop checks the space it needs first and names the biggest home folders to leave out | built in |
| REKTify | All of REKTify, the HyprStack.io security app, with its own tabs and keys. It opens on the **Report**: a system and network security report (posture, findings by severity, device inventory, what's done right and a phased hardening plan, exportable as PDF or HTML) built from this computer's state, the hardening audit and nmap scans of your network. Then the **Checklist** (hardening, Wazuh, Arch CVEs, rootkits, links and email in one list), **Hardening** checks modelled on Lynis and the CIS benchmarks with fixes you see and approve before they run, and can revert, **Lynis**, **Links & Email** (score a URL or check an email's headers) and **Network** (traffic, open ports, one-click nmap presets, the firewall and app isolation). The **Setup** button beside Audit opens REKTify Setup, which puts its shield on the bar or the side dock and picks its accent | nothing extra: REKTify is OmaCraft's own code (`src/rektify/`), and its root helper, checks and link scanner install with OmaCraft in `/usr/lib/omacraft/rektify/`. Optional tools (nmap, tcpdump, lynis, rkhunter, Suricata, Tor) light up their parts |
| Alienflare | The Alienware x15's per-key lighting: designs drawn with the keys, 30 animations (comets, fireflies, lava lamp, plasma, pong, a ghost typist, your own text scrolling in square letters and more), painting key by key, colours of their own or, with *Theme colours* on, only colours found in the active wallpaper (following every wallpaper), brightness, vividness, speed, and the lid logo and ring | AlienFlare (`alienflare` and its `alienflare.service`) |

## Install

OmaCraft is made for **Omarchy 4**: Arch Linux, Hyprland 0.53 or newer with Lua
config, and the Quickshell-based Omarchy shell. x86_64 is the tested platform;
aarch64 (Omarchy on Apple Silicon) is allowed to build from source but hasn't
been tried yet.

From the AUR:

```sh
yay -S omacraft
```

Or build a release yourself:

```sh
sudo pacman -S --needed base-devel git
git clone --branch v0.4.0 https://github.com/hyprstack-io/omacraft.git
cd omacraft
bin/install
```

Either way pacman brings in everything it needs to run: Qt 6 and its web view,
Quickshell, Hyprland, Python with Pillow, Node.js and the smaller tools the
pages call. OmaCraft then shows up in the app launcher. Each
[release](https://github.com/hyprstack-io/omacraft/releases) also has a built package
for x86_64, for `sudo pacman -U omacraft-*.pkg.tar.zst`.

Releases are signed by HyprStack.io, key
`DCF4FDCECBA1F840BF9C178C38A95C756403AFF6`. The AUR package only builds from a
tag that key signed; yay and paru offer to import the key the first time. To
check by hand:

```sh
gpg --keyserver hkps://keyserver.ubuntu.com --recv-keys DCF4FDCECBA1F840BF9C178C38A95C756403AFF6
# (or gpg --import keys/pgp/*.asc from the AUR repo)
git verify-tag v0.4.0                               # in a clone
gpg --verify omacraft-0.4.0-1-x86_64.pkg.tar.zst.sig # a release package
```

Then check the machine. This changes nothing, and its output is what a bug
report needs:

```sh
omacraft-doctor
```

For the whole picture, open the **OmaDamn Dashboard**: from **About** in OmaCraft, or with `omacraft omadamn` in a terminal of at least 140×40. On one screen it shows:

- every plugin's state;
- the doctor's checks;
- the shell's warnings per day and per plugin, for the last 14 days, with crashes marked;
- OmaCraft's caches, days since the last update, and the machine;
- the shell's journal, live.

It follows the Omarchy theme as it changes and changes nothing itself. Keys `1`–`5` show or hide its parts, `Tab` and the arrows pick a row, `Enter` opens it, `c` copies it, `e` saves a Markdown report to `~/omacraft-reports`, `r` rescans and `q` quits. Piped, with `NO_COLOR` or with `--plain`, it prints that report instead. `--no-anim` skips the opening animation.

| You have | What works |
| --- | --- |
| Omarchy 4 | Everything |
| Omarchy 3 or older | Not supported: it has no Quickshell shell, so update first |
| Arch with Hyprland and Quickshell, no Omarchy | The package installs and the window opens, and the doctor says what's missing, but plugins won't load: they run inside `omarchy-shell` |

The Alienflare page appears only on Alienware machines. Boot Splash works with
Limine or any boot loader that uses `mkinitcpio`, and OmaBuilds needs `archiso`
and `squashfs-tools`.

To remove it, take plugins out from the Plugin Suite page first so the shell
stops loading them, then `sudo pacman -R omacraft`. pacman prints what's left
behind and how to clear it.

The package carries every plugin OmaCraft manages, in
`/usr/share/omacraft/plugins`: omacraft.bar, Studio (the Launcher and hyprskin,
behind the Wallpapers page), Side Dock, Burn My Windows, Window Transitions,
omascii, Folder trays, the Wallpaper picker and Dotfile Generator. Nothing
else has to be cloned: *Install* on a plugin's card links it into the shell
from there, and the plugins update with the package. A plugin whose project
is checked out where its *Code location* points is linked from there instead,
for working on it.

Some extras are optional and come from elsewhere; their pages offer to
install them or say what's missing:

| For | Package |
| --- | --- |
| Building ISOs in OmaBuilds | `archiso`, `squashfs-tools` |
| The animated boot splash intros | `ttfx` (Omarchy repo) |
| The boot screen | `plymouth` |
| The matugen, pywal and flavours wallpaper schemes | `matugen`; `python-pywal16` and `flavours` (AUR) |
| Alienware keyboard lights | nothing extra: `omacraft-lights.service` (`omacraft lights-daemon`) and a udev rule giving the logged-in user the lighting controllers come with OmaCraft |
| Dotfile Generator popped out into its own window | `python-pyqt6-webengine` |
| ROFIoma | `rofi`, `wl-clipboard`, `wtype`, `swaync` |

## How it works

The bar and the dock have to live inside the Omarchy shell, so they stay
shell plugins. OmaCraft manages them from the outside, through the same
routes the plugins and Omarchy already offer:

- **Installing** links a plugin's code into `~/.config/omarchy/plugins`: its
  project when it is checked out, else the copy the package carries. Or it
  brings back one OmaCraft set aside. **Removing** disables it, then removes
  the link, or moves a real folder to `~/.local/share/omacraft/stash`.
  Nothing is ever deleted. Where each plugin's code lives is under *Code
  location* on its card, saved in `~/.config/omacraft/sources.json`.
- **Switching on and off** happens in OmaCraft, not through icons on the bar.
  The shell loads a plugin whenever `shell.json` names it, so switching one on
  lists it in `plugins[]` and takes its own icon off the bar, and switching it
  off lists it in `disabledPlugins[]`. `omarchy plugin enable` would put a bar
  widget back on the bar, so OmaCraft makes these edits itself, in place,
  touching only that plugin's entries. What belongs on the bar stays there:
  folder trays, and Studio's launcher button (your Omarchy menu). The bar
  itself is switched with `omarchy bar use|reset`.
- **Settings** go through each plugin's own command or IPC: `omarchy-animations`,
  `omascii` and `omarchy-shell agentdock set …`. When the dock isn't running,
  OmaCraft writes its `state.json` itself. Launcher's style goes to
  `launcher-style.json`, rewritten in place so the launcher's file watcher
  stays on it.
- **The bar** is edited by OmaCraft itself. omacraft.bar draws whatever
  `shell.json`'s `bar` section says and follows that file, so OmaCraft keeps
  its own copy of the section (position, transparency, centre anchor, layout,
  style), changes it, and writes it back in place a moment after each edit,
  touching nothing else in the file. Undo, redo and Revert (to the bar as it
  was when OmaCraft opened) are OmaCraft's. Imported themes keep only
  omacraft.bar's style keys. The themes and layouts are read from Studio's
  `bar/data/Presets.js` when it's there (it adds HANCORE), otherwise from
  omacraft.bar's `data/Presets.js`; your themes stay in
  `~/.config/omarchy/omacraft.bar/themes.json` and exports go to its `exports/`.
- **Burn My Windows** writes `~/.config/omarchy/burn-my-windows.json` in place, which
  the shell plugin follows live, and draws its previews with the plugin's own
  compiled shaders. "Play on this window" asks the shell (`omarchy-shell burn
  preview`) to run the effect on OmaCraft's window; the close keys are switched
  with the plugin's `omarchy-burn keys on|off`.
- **Marketplaces** read `plugins.omarchy.org/catalog.json` and the links on
  `omarchy.org/themes` (no catalogue file sits behind that page), keep a copy in
  `~/.cache/omacraft/market` and refresh it after six hours or on `R`. Only https
  GitHub repositories and pictures on Omarchy's own hosts are accepted, listing
  text is drawn as plain text, and Omarchy's own tools do the cloning, checking
  and placing. Plugins run unsandboxed in the shell, and installing fetches the
  repository's latest code, so a verified badge isn't a guarantee.
- **Control-centre widgets** are swaync instances (`label#x`, `buttons-grid#x`,
  `slider#x`, `menubar#x`) kept in `notify.customWidgets` in `rofioma.json`. A
  pack is a `.json` of `{"widgets": [{id, name, glyph, description, config}]}`
  where `config` is swaync's `widget-config` for it; the commands it would run
  are shown before it installs.
- **Wallpaper** runs the Studio plugin's `hyprskin` for everything (search,
  library, favourites, colours, settings), so OmaCraft and the Studio hub
  always agree; the shell's Studio service draws the wallpaper.
- **Wallpaper colours reach OmaCraft's parts.** hyprskin's theme recolours
  whatever reads the Omarchy theme. The parts that keep colours of their own
  follow it once switched to their theme mode, under *OmaCraft's parts that
  follow too* on the Wallpapers page's colours tab: omacraft.bar's style
  (hyprskin's `colorizeBar`), the window border (a `wallpaper` gradient
  OmaCraft writes to `animation-presets.json` from the theme's accent and
  hues), Side Dock and Burn My Windows (`theme`), Launcher (the `omarchy`
  scheme) and Boot Splash (the theme's colour names). Turning wallpaper colours
  on makes them all follow. Each part's own colours are kept in
  `~/.config/omacraft/theme-sync.json` and come back when it stops following.
  OmaCraft installs a `theme-set` hook (`70-omacraft-colors`) that runs
  `omacraft --sync-colors` after every theme switch, so the border gradient
  follows each new wallpaper while OmaCraft is closed.
- **An underlined bar** leaves its text on the bar, but omacraft.bar draws it in
  `fg`, the dark segment ink in most of its themes. After a theme, shape or
  background change (and after every theme switch, through the hook) OmaCraft
  sets `fg` to a colour that reads on the bar when the old one doesn't. A text
  colour you set yourself is left alone.
- **Folder trays** are entries of the `omacraft.folders` bar widget in
  `shell.json`, one per folder, with its apps inline. `omarchy bar put` keeps a
  single copy of a widget, so OmaCraft adds, edits and removes folder entries
  in `shell.json` itself, rewritten in place so the shell reloads the bar. It
  touches nothing else there. The plugin's code is in `plugins/omacraft.folders/`.
- **Dotfile Generator** (HyprCraft) runs in a web view, served from its build through a private
  `hyprcraft://` scheme. OmaCraft uses the installed plugin's `app/` folder,
  then `~/Projects/HyprCraft/omarchy-plugin/app`, then the copy the package
  carries. Exports are saved to `~/Downloads/HyprCraft`.
- **OmaBuilds** is hyprbuildz's code, and keeps its settings in
  `~/.config/hyprbuildz/config.json`.

Side Dock needs one shell restart after updating it, so its new `set`
IPC call loads (*Restart shell* in the sidebar).

Every page follows the Omarchy theme's accent and updates when the plugins'
files change.

### The lock and login screens

The lock stays a draft until you press **Use this lock**, which swaps out whatever lock is in use (Lock Screen Explorer, say) and asks the shell to confirm. If it doesn't answer, the old lock goes straight back. Turning it off puts back what it replaced, and the shell is never left without a lock.

`plugins/lock` is Omarchy's own lock service: PAM, the session lock and the fingerprint reader are unchanged. Its settings file holds looks only, and every value is range-checked wherever it's read, so a damaged file can't hide the password field or stop it taking keys. Unlock transitions run on a timer capped at 0.8 seconds, which releases the session whatever the effect does.

The login screen is applied, not live, since SDDM's files take your password. `/usr/lib/omacraft/omacraft-login` does that work as root. It allows a fixed list of settings, checks every value, and reads pictures as you, so it can't be pointed at a file you couldn't open. Theme colours are fixed when you apply, because the greeter runs before any theme exists. Going back to Omarchy's login deletes OmaCraft's override files; Omarchy's own are never edited.

OmaCraft never runs as root itself. Everything that changes the system goes through one of four root-owned helpers in `/usr/lib/omacraft`, run with pkexec. Their polkit actions name each helper's exact path and, for OmaBuilds and Screensaver, each task, so the password prompt says which task it's for (building, erasing a drive, installing the hook):

| Helper | Used by | What it may do |
| --- | --- | --- |
| `omacraft-login` | Lock & Logon | Write the SDDM theme and `/etc/sddm.conf.d/zz-omacraft-*.conf` |
| `omacraft-iso` | OmaBuilds | Build an ISO, write one to a drive you confirmed by name, install archiso |
| `omacraft-screensaver` | Screensaver | Install or remove its hook at `/usr/local/bin/omarchy-screensaver`, never over another program's file |
| `omacraft-bootsplash` | Boot Splash | Set an installed Plymouth theme and rebuild the initramfs |

Each helper checks its own arguments and runs only root-owned scripts installed beside it, never a file you hand it. A build run from the source tree has no helpers: install the package (`bin/install`) first. `omacraft-doctor` says whether they're there.

With automatic login on, which is Omarchy's default on an encrypted disk, the login screen only shows after you log out. The Login tab says so, and turning it off means a second password at boot.

## Shortcuts
Keybinding shortcuts also available directly within any terminal. 
| `Run` : `omacraft-keys`  | and press enter |

| Key | Action |
| --- | --- |
| `1` … `9`, `Ctrl 1` … `Ctrl 9` | Switch to the first nine pages |
| `Ctrl PgUp` / `Ctrl PgDn` | Previous / next page |
| `Ctrl R` | Restart the Omarchy shell |
| `F1` | About Us: version, credits and licences |
| `Esc` | Close, dismiss, or leave a field |
| `Q`, `Ctrl Q` | Quit (asks first while an ISO builds) |
| `?` | Show the shortcuts, with the page's own |
| **Lock & Logon** | |
| `L` / `I` / `G` | Lock, Idle and Login tabs |
| `P` | Play the transitions on the stage |
| `Ctrl Z` | Undo the last change |
| `Ctrl Enter` | Apply the login design |
| **Plugins** | |
| Arrows | Choose a plugin |
| `Space` | Switch it on or off |
| `I` / `Del` | Install / remove it |
| `B` | Move every plugin's bar icon into OmaCraft |
| `Enter` | Open its page |
| Click the title | Play it again |
| **Window Transitions** | |
| `P` `M` `B` `L` | Presets, Motion, Borders, Lua |
| Arrows, `Space` | Choose a preset (it plays on the stage), apply it |
| `T` | Animations off, or back on |
| `+` `-` `0` | Faster, slower, preset speed |
| `Ctrl Z` / `Ctrl Shift Z` | Undo / redo |
| **Burn My Windows** | |
| `C` / `O` | Edit the closing / opening effects |
| `P` | Play the picked effect on OmaCraft's own window |
| `R` | Any effect, at random |
| `E` | All window effects on or off |
| **Side Dock** | |
| `L` `I` `A` `P` | Looks, Items, Agents, Placement |
| `Delete` | Take the picked item off the dock |
| `Space` / `S` | Show or hide the dock / its own settings card |
| **Wallpapers** | |
| `W` `L` `F` `D` `C` | Wallhaven, Library, Favourites, Folders, Colours |
| `N` | Next wallpaper |
| `T` | Rebuild Omarchy's colours from the wallpaper |
| `Ctrl F` | Search Wallhaven |
| Right-click | A wallpaper's options: keep colours, favourite, delete from the library |
| **Main Bar** | |
| `T` `W` `S` `F` | Themes, Widgets, Style, Folders |
| `H` | Hide the picked widget from the bar (its plugin stays on) |
| `R` | Shuffle: a random look in random colours |
| `Delete` | Take the picked widget off the bar |
| `Ctrl Z` / `Ctrl Shift Z` | Undo / redo |
| **Marketplaces** | |
| `/` | Search |
| `[` / `]` | Previous / next page |
| `R` | Fetch the catalogue again |
| **Launcher** | |
| `L` / `Shift L` | Next / previous layout |
| `C` / `Shift C` | Next / previous colour scheme |
| `T` / `Shift T` | Next / previous transition |
| `R` | A random layout and scheme |
| `O` | Open the launcher |
| **ROFIoma** | |
| `T` / `Shift T` | Next / previous tab |
| `O` | Open the tab's popup (Notifications: send test notifications) |
| **Boot Splash** | |
| `↑` `↓` | Browse fonts, using each one |
| `Ctrl F` | Search |
| `Ctrl P` | Play the intro |
| `Ctrl S` | Save to My boot screens |
| `Ctrl Enter` | Apply to the boot screen |
| **OmaBuilds** | hyprbuildz's keys: `Space` build, `P` profile, `F` write to USB, and the rest under `?` |

`omacraft pick [tab]` opens the wallpaper picker (below) without the window.
`omacraft <page> [tab]` opens on a page: `plugins`, `wallpaper`, `animations`,
`effects`, `dock`, `bar`, `launcher`, `rofioma`, `ascii`, `hyprcraft`, `iso`, `market` or `themes`; e.g.
`omacraft wallpaper colors` or `omacraft bar folders` (the bar also takes
`looks`, `colours`, `widgets`, `hidden`, `presets` and `style`; Window Transitions `motion`,
`borders` and `lua`; ROFIoma `power`, `menus`, `symbols`, `keybinds`, `notify` and `look`; the dock `items`, `agents` and `placement`; OmaBuilds
`contents`, `options` and `log`). Pages past the ninth
are reached with `Ctrl PgUp` / `Ctrl PgDn`.

### The wallpaper picker

`omacraft.wallpicker` is a shell overlay: Omarchy's background switcher
(the slanted previews of `SUPER CTRL W`) holding OmaCraft's wallpapers, in
four tabs: **Theme** (the theme's backgrounds, as Omarchy lists them),
**Search Wallhaven**, **Library** and **Favorites**. Its data is hyprskin's, the
same as Wallpapers: it opens on OmaCraft's last search, and its hearts and
downloads show on the page and the other way round. Picking one runs
`hyprskin apply`, which downloads a Wallhaven pick into the library, sets
it and, while wallpaper colours are on, rebuilds the theme for the rest of
Omarchy (and, through the theme-set hook, OmaCraft's own parts). The
OmaCraft window is never opened or unfolded.

Install it, enable it and give it a key on Wallpapers (*Picker key*;
`SUPER ALT W` by default). The key goes in `~/.config/hypr/omacraft_wallpicker.lua`,
which `hyprland.lua` loads. It also opens with `omacraft pick [tab]` or
`omarchy-shell shell toggle omacraft.wallpicker '{"tab":"wallhaven"}'`.

| Key | In the picker |
| --- | --- |
| `←` `→`, `Tab`, wheel | Browse |
| `↑` `↓`, `Ctrl Tab`, `Ctrl 1`–`4` | Switch tabs |
| typing | Filter the tab; on Wallhaven, the search (it runs as you pause, or on `Enter`) |
| `Enter`, click the front card | Set it, with its colours when wallpaper colours are on |
| `Shift Enter` | Set it and keep the theme |
| `Ctrl F`, click the heart | Favourite |
| `Ctrl R` | Read the tab again |
| `Esc` | Clear the typing, then close |

### HyprVYZR

`omacraft.hyprvyzr` (source in `~/hyprstack.io/hyprvyze/plugin`) puts Kasm
Workspaces on the desktop. A workspace can come from three places:

- a Kasm server elsewhere, reached through its Developer API;
- a Kasm server installed on this machine (*This machine* installs one in a
  terminal, checking the download's sha256 first);
- Kasm's images run straight in Docker, with no server at all.

The HyprVYZR page signs in to servers. The API key goes to the keyring and
never into OmaCraft's settings.

Every workspace shows in a carousel, which is the wallpaper picker's code with
workspaces in place of wallpapers. Its tabs are *All*, *Remote*, *Local*,
*Native* and *Running*, and each tab can have its own key in
`~/.config/hypr/omacraft_hyprvyzr.lua` (`SUPER ALT V` suggested for *All*).
The carousel also opens from the bar folder and the side dock.

A session opens in its own window (`omacraft kasm-view`, a separate process).
That window can float as a popup or tile, and can minimise to the bar folder,
where a badge counts what's waiting. *Look & dashboard* rebuilds Kasm's own
dashboards in the current Omarchy theme, on the server over SSH or here with
sudo.

| Key | In the carousel |
| --- | --- |
| `←` `→`, `Tab`, wheel | Browse |
| `↑` `↓`, `Ctrl 1`–`5` | Switch tabs |
| typing | Filter |
| `Enter`, click the front card | Start it as a popup; on *Running*, bring it back |
| `Shift Enter` | Start it tiled |
| `Ctrl X` | End the running session in front |
| `Ctrl R` | Ask the servers again |
| `Esc` | Clear the typing, then close |

| Key | In a session window |
| --- | --- |
| `Ctrl Shift M` | Minimise to the bar |
| `Ctrl Shift T` | Tile, or pop out again |
| `Ctrl Shift F` | Fullscreen |
| `Ctrl Shift R` | Reload |
| `Ctrl Shift W` | End the session (asks first) |

Closing or minimising OmaCraft folds it into a small tab on the screen's
edge (bottom centre at first). Drag the tab anywhere round the edge and it
stays there, across runs (`~/.config/omacraft/edge-tab.json`); click it, or
launch OmaCraft again, to bring the window back. `Q`, `Ctrl Q` or the tab's
own button quit. Only one OmaCraft runs: launching it again with a page opens
that page in the one already running.

## Development

```sh
bin/build     # build/omacraft
bin/test      # Qt Test, offscreen
bin/install   # makepkg -fsi, so it shows up in the launcher
bin/release check         # everything that must hold before tagging
bin/release aur           # pin the tagged tarball's checksum for the AUR
```

To release: set the version in `VERSION` and `packaging/aur/PKGBUILD`, commit,
run `bin/release check`, then tag and push. CI builds and installs the package
on a clean Arch container, and on a tag drafts a GitHub release with it.
`bin/release aur` then prepares `packaging/aur` for pushing to the AUR repo.

Every component lives here, in its own folder named after its plugin id:
`plugins/omacraft.bar/`, `plugins/omacraft.burn/`, `plugins/omacraft.studio/`
and so on. That folder is the only copy of its code: edit it there. The
package installs each to `/usr/share/omacraft/plugins/<id>/`, and switching
one on in OmaCraft links `~/.config/omarchy/plugins/<id>` to it. Running
`build/omacraft` from a checkout links the checkout's `plugins/<id>` instead,
so edits show up after `omarchy restart shell`. `bin/release check` refuses a
folder that isn't named after its id, or an id that doesn't start `omacraft.`.

`OMACRAFT_SCREENSHOT=out.png build/omacraft bar` saves the window after it
settles (or after `OMACRAFT_SCREENSHOT_DELAY` ms) and quits. With
`QT_QPA_PLATFORM=offscreen` it works without a display. `OMACRAFT_SHOW_LIGHTS=1`
lists the Alienflare page on any machine, and `omacraft lights` opens it
without that. The Dotfile Generator web
view only draws on a real one.

### The project page

`docs/` is the GitHub Pages site (Settings → Pages → *Deploy from a branch*,
`main`, `/docs`): this repository laid out the way GitHub shows it, in
OmaCraft's look, with the Wallpapers, Window Transitions, Burn My Windows and
Boot Splash pages running in the browser. It's static, with no build step for
the site itself. After committing, refresh the files, commit list, languages
and README it shows, and the README's animated title:

```sh
node docs/tools/build.mjs         # docs/assets/js/repo.js and the FIGlet font list
node docs/tools/readme-title.mjs  # docs/assets/readme-title.svg
```

The theming, transition and Burn engines and the TheDraw fonts come from the
hyprstack.io OmaCraft site; the intro effects are reimplemented in
`docs/assets/js/ttfx.js` under omascii's effect names. `docs/` is left out of
release tarballs (`.gitattributes`), so the AUR package doesn't download it.

## License and credits

OmaCraft and its plugins are © 2026 HyprStack.io | under the MIT license in
[`LICENSE`](LICENSE); Dotfile Generator's manifest states Apache-2.0. The theme watcher and portal file picker are adapted from
[Omacut](https://github.com/omacom/omacut) (MIT, David Heinemeier Hansson), and
the whole app follows how [Omarchy](https://github.com/omacom/omarchy)'s own
apps are built. omascii bundles [figlet.js](https://github.com/patorjk/figlet.js)
and its fonts (MIT), Studio's bar presets include themes converted from
[HANCORE waybar-themes](https://github.com/HANCORE-linux/waybar-themes) (MIT),
and the Burn My Windows page follows the ideas of Simon Schneegans'
[Burn My Windows](https://github.com/Schneegans/Burn-My-Windows), with every
shader written from scratch. Everything OmaCraft includes, adapts, runs or
was inspired by is listed, with its license, in
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).
