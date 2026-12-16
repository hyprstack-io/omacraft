# REKTify inside OmaCraft

REKTify is OmaCraft's security section (formerly the separate hyprsec /
REKTify 2 project; all of it is licensed to OmaCraft under MIT by its author —
`src/rektify/LICENSE.md`). Page `rektify`; `omacraft rektify <tab>` opens a
top tab (`report checklist findings lynis links network`) or a Network
sub-tab (`traffic ports scan firewall rules isolation privacy ids`).

## Architecture

- `src/rektifyhost.*` builds REKTify lazily in a **child QML context**, so
  REKTify's `theme` doesn't clash with OmaCraft's. Context objects:
  `theme backend hub network scanner isolation report ids privacy netdiag`.
  Class names that clash with OmaCraft's carry a `Rektify` prefix
  (`RektifyTheme`, `RektifyPortalFilePicker`, `RektifyFilePicker`); files are `rk_*`.
- Lib dir: `/usr/lib/omacraft/rektify` (`RektifyHost::kLibDir`); a checkout
  build falls back to `packaging/helpers/rektify` (`checkoutLibDir`).
- `Backend` (`rk_backend.*`) runs `rektify-helper` through pkexec and parses
  its `@@` protocol (`rk_helperstream.*`). polkit action
  `io.github.sk33m.omacraft.rektify` (own policy file, `auth_admin_keep` so a
  fix and its re-check ask once).

## The helper (`packaging/helpers/rektify/rektify-helper`)

Bash, sources `lib.sh`. Verbs: `audit [ID…]`, `fix ID…`, `revert ID`,
`restore-file`, `lynis`, `rkhunter`, `install-tool NAME`, `listeners`,
`capture IFACE PRESET SECONDS`, `firewall`, and the system tasks:

| Verb | What | Undo |
|---|---|---|
| `ids-enable IFACE` | fetch ET Open rules if none, write `/etc/omacraft/ids.env`, `suricata -T`, enable `omacraft-ids.service` | `undo ids` |
| `ids-disable`, `ids-update-rules` | | |
| `ids-prestart` | run by the unit as root: log dir/eve.json 0640 root:group, rotate > 64 MiB | |
| `tor-enable client`, `tor-disable` | `/etc/tor/torrc.d/50-rektify.conf` (client only, 127.0.0.1:9050, IsolateDestAddr, SafeSocks, DNSPort 9053, cookie ControlPort) + `%include` in torrc | `undo tor` |
| `mac-random stable\|random\|off` | NetworkManager `conf.d/50-rektify-mac.conf` or iwd `AddressRandomization` | `undo mac` |

Each task journals files under `$BACKUPS/TASK-<name>/<stamp>`, prints
`@@TASK verb 0|1`, and on failure restores what it wrote (`abort_task`).
In the GUI: `Backend::systemTask(verb, arg)` with `systemTaskAllowed`;
emits `operationFinished("task-" + verb, ok)`. `installTool` allows
`tcpdump nmap tor torsocks proxychains-ng nyx torbrowser-launcher`.
Refusals are tested in `tests/rektify_helper_tests.sh` — add one for every
new argument.

65 checks in `checks/` (Lynis/CIS/Wazuh SCA mapped). The link scanner
(`scanner/server.cjs`) is vendored.

## IDS (Network → IDS) — `rk_idsengine.*`, `rk_ids.*`, `IdsView.qml`

- **Sentinel** (no root): `IdsEngine::Watch`, run by `omacraft rektify-watch`
  (user unit `omacraft-rektify-watch.service`), ticks every 2 s: ARP table
  (router MAC change / duplicate → critical; new device → low), new
  non-loopback TCP listeners (medium), promiscuous cards (high), gateway/DNS
  change, kernel firewall-drop lines from `journalctl -k -f` → `ScanDetector`
  (15 ports / 60 s from one source → high). First tick is the baseline.
- **Suricata** (AUR, optional): `omacraft-ids.service` with
  `ids/suricata.yaml` (alerts-only eve.json in `/var/log/omacraft-ids`,
  af-packet, ET Open rules in `/var/lib/suricata/rules`). The watcher tails
  eve.json (inode/offset kept across restarts).
- Alerts: `~/.local/state/omacraft/rektify/ids-alerts.jsonl` (0600, bounded);
  settings `~/.config/omacraft/rektify-ids.json` (notifyLevel + per-detector
  switches). `AlertGate`: same key once per 10 min, ≤ 6 notifications/min,
  rest summarised. Notifications via `notify-send` (critical urgency for
  high+), action opens `omacraft rektify ids`.
- Missing Suricata → the Suricata card shows **Install Suricata**, which
  opens `xdg-terminal-exec -- yay|paru -S --needed suricata` and polls until
  it lands.

## Privacy (Network → Privacy) — `rk_privacy.*`, `PrivacyView.qml`

Six steps: Tor (install/enable/check via `curl --socks5-hostname
127.0.0.1:9050 https://check.torproject.org/api/ip`), proxychains4
(`Privacy::proxychainsConfig` → strict_chain + proxy_dns, saved only to
`~/.proxychains/proxychains.conf`, old kept as `.bak`, content validated
line by line), torsocks, MAC randomisation, Tor Browser, leak checks.

## Scanning — `rk_portscanner.*`, `ScanView.qml`, `rk_netdiag.*`

nmap presets in `presetTable()`: `-sT`/`-sn` only (no root), grouped
Discover / Audit / Devices (router, web, files, remote, iot, databases,
mail). Scripts must be nmap `safe` or `version`; the one exception is
`ssl-enum-ciphers` — `nmapPresetScriptsAreSafe` checks against the
installed `script.db`. Targets: `self`, `lan`, `gateway`, or a private
address/range (public targets refused). `NetDiag` = Network health card:
link → router ping → 9.9.9.9 ping → DNS → captive portal
(`http://ping.archlinux.org/nm-check.txt`) → tracepath PMTU.

## Suggestions (best practice as placeholders, never applied)

- Rule builder: `suggestFor(rule)` in `RulesView.qml` → placeholders + a
  "Suggested:" line; a "Good firewall practice" card.
- App isolation: `Isolation::suggest(name, slug, categories)` (C++, tested);
  the form starts closed, suggestions show as "· suggested" marks and
  placeholder text with a reason.

## Tests

`tests/rektify_suite_tests.cpp` (REKTify's original suite),
`tests/rektify_ids_tests.cpp` (IDS, privacy, netdiag, isolation
suggestions, system-task allowlist), `tests/rektify_tests.cpp` (host,
`rektifyLivesInOmacraft`), `tests/rektify_helper_tests.sh`.

## Not verified live (as of 2026-12-16)

Suricata was not installed, so `omacraft-ids.service` and `suricata.yaml`
never ran (`ids-enable` runs `suricata -T` and rolls back on failure). Tor
enable, MAC randomisation, the watcher as a real service and a real
notification were not exercised on the live system; the IDS, privacy and
health-check pages were checked offscreen.
