# REKTify in OmaCraft + REKTify for Firefox: design

Date: 2026-12-08. Decisions taken with the user: REKTify 2's UI is copied into
OmaCraft (the Key Lights / AlienFlare model); the Firefox extension scans typed
URLs and can optionally gate every navigation; it lives in its own project,
`~/Projects/rektify-ff`, and reaches the scanner through a native messaging host.

## 1. OmaCraft: a "REKTify" section

### Sidebar
A new section **REKTify** in `Main.qml`'s `pages`, between *Kasm Workspaces* and
*Omarchy Marketplace*, with two pages (decided 2026-12-08):

| Page id | Sidebar name | What it is |
|---|---|---|
| `rektify` | REKTify | The whole REKTify app, with its own tabs (Checklist, Hardening, Lynis, Links & Email, Network) |
| `rektify-setup` | REKTify Setup | OmaCraft's own page: install state, bar/dock placement |

### Upstream first (REKTify repo, `~/Projects/hyprsec`)
`Main.qml`'s body moves into **`RektifyView.qml`** (an `Item`) with
`property bool embedded` and `property bool active`. `Main.qml` becomes a thin
`ApplicationWindow` around it, so the standalone app is unchanged. When
embedded: shortcuts become `Qt.WindowShortcut` and are enabled only while
`active` (they must not fire on other OmaCraft pages), `Q` doesn't quit
OmaCraft, and the "Running from the source tree" line is hidden.

### Copies in OmaCraft (`src/rektify/`)
`bin/sync-rektify [--check]` copies REKTify's unprivileged backend
(`backend hub checklist catalog sources cvesource wazuhsource rektifyclient
findingsmodel helperstream network netparse rulegen portscanner isolation theme
portalfilepicker filepicker`) and every QML file except `Main.qml`. Copied C++
files get an `rk_` file prefix and three declared renames (`Theme`,
`PortalFilePicker`, `FilePicker` → `Rektify…`), because OmaCraft has classes of
those names. `--check` re-applies the transform and fails on any difference.
QML is served from `qrc:/rektify/` with REKTify's own `qmldir` (its `Style`
singleton can't collide with OmaCraft's files).

### Hosting: no global names
`RektifyHost` (C++, `src/rektifyhost.*`) owns REKTify's six objects and creates
`qrc:/rektify/RektifyView.qml` in a **child QML context** where `theme`,
`backend`, `hub`, `network`, `scanner` and `isolation` mean REKTify's objects.
OmaCraft's root context keeps its own `theme`. The objects are created lazily,
the first time a REKTify page opens, so OmaCraft's start-up doesn't pay for
them or spawn the scanner.

### Privilege
OmaCraft never runs anything as root itself. Hardening work goes through
REKTify's installed helper, `/usr/lib/rektify/rektify-helper`, via pkexec and
REKTify's polkit policy, which names that exact path, so OmaCraft gets no new
policy. The scanner is `/usr/lib/rektify/scanner/server.cjs`. Without the
`rektify` package the pages show `NotInstalled` (package name, `yay -S rektify`
hint) and nothing runs. `rektify` becomes an optdepend of `omacraft`.

### Plugin + bar/dock icon
- New shell plugin **`omacraft.rektify`** (`plugins/rektify/`, kept in
  OmaCraft like `folders`): a bar widget drawing a shield, tinted by the last
  hub score from `~/.local/state/rektify/hub.json` (read-only, polled). A click
  runs `omacraft rektify`. Listed on the Plugin Suite page.
- REKTify Setup page: **On the bar** (adds/removes the widget in `shell.json`'s
  bar layout in place, like HyprVYZR's `setOnBar`) and **On the dock** (a side
  dock item launching `omacraft rektify`, through `AgentDock`, like
  `setOnDock`). Both off by default.

## 2. REKTify for Firefox (`~/Projects/rektify-ff`)

- **Toolbar field**: Firefox can't put a real text field into the toolbar, so
  the toolbar button beside the address bar opens a popup that is just the
  field, focused (`Alt+Shift+R` opens it too), plus an `rk <url>` keyword in
  the address bar itself. Enter scans; nothing loads until you choose **Open**.
- **Report**: the latest scan is an expandable header (`<details>`) — grade,
  score, host, risk — which opens into the full report: score breakdown,
  threats with remediation, TLS, headers, DNS, phishing signals, redirects.
- **History**: the last 10 scanned URLs, newest first, each the same
  expandable header holding its full report (in `storage.local`; *Clear*).
- **Gate** (off by default): every top-level navigation is redirected to an
  extension page that scans first, then offers Proceed / Go back; a verdict is
  cached for 10 minutes; `about:`, `moz-extension:`, `file:` and loopback are
  never gated.
- **Native host** `rektify_ff_host.py` (Python stdlib): starts REKTify's
  installed scanner on 127.0.0.1 with a random port and token, forwards
  `{scan: url}` and returns the result. The token never reaches the
  extension or web pages; the host only accepts `http`/`https` URLs ≤ 2048
  chars; the scanner stops when Firefox disconnects. The host manifest lists
  only this extension's id. `install.sh` / `uninstall.sh` place it in
  `~/.mozilla/native-messaging-hosts/`.
- Report rendering uses DOM APIs only (no `innerHTML` with scan data) and a
  strict extension CSP.

## Verification
OmaCraft: `bin/build`, `bin/test` (+ a test for the sync transform and the
host's child context), offscreen screenshots of each REKTify page.
REKTify: build and its tests after the `RektifyView` split.
rektify-ff: `web-ext lint` if available, host unit test against a fake scanner,
renderer test with a sample result. Not testable here: the live polkit prompt,
the live bar/dock, Firefox itself.
