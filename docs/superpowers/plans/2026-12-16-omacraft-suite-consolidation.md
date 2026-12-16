# OmaCraft Suite Consolidation + REKTify Network Defence — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make OmaCraft the only home of every component (shell plugins, REKTify, AlienFlare copies), rename `omabar16` to `omacraft.bar`, then add IDS, Privacy, presets and suggestions to REKTify.

**Architecture:** Components live in `plugins/<id>/` and ship to `/usr/share/omacraft/plugins/<id>/`, linked into `~/.config/omarchy/plugins/` when on. REKTify's C++/QML in `src/rektify/` becomes owned code; its root helper tree moves to `packaging/helpers/rektify/` → `/usr/lib/omacraft/rektify/`. New REKTify C++ classes are exposed through `RektifyHost`'s child context.

**Tech Stack:** C++20 / Qt 6 Quick (qmake6), bash root helper via pkexec/polkit, Suricata (AUR), systemd system + user units, nmap.

**Spec:** `docs/superpowers/specs/2026-12-16-omacraft-suite-consolidation-design.md`

## Global Constraints

- Component folder name == manifest `id`, and every OmaCraft id starts `omacraft.` (third-party ids untouched).
- GUI never runs as root; root work only through `/usr/lib/omacraft/rektify/rektify-helper` (polkit action names that exact path); helper args validated against fixed lists; config text fixed in the helper.
- Every system change journalled for undo; every user file write atomic (QSaveFile) with a `.bak` of what was there.
- Suggestions are placeholder text only: nothing filled in or applied for the user.
- Build `bin/build`, test `bin/test` green after every task.

## Review Focus

1. A user upgrading with `omabar16` as their bar: after migration the bar still runs, `shell.json` names `omacraft.bar`, the old data folder still resolves. → test `barMigrationRewritesShellJsonOnce` (Task 2).
2. The migration runs twice (or on a machine without omabar16): no change, no backup spam. → same test, second call returns false.
3. Suricata not installed / helper too old: the IDS tab shows an Install button and says what's missing, never a dead toggle. → test `idsReportsMissingSuricata` (Task 5).
4. Alert floods (a port scan = hundreds of eve lines): notifications are deduped and rate-limited. → test `alertGateDedupesAndRateLimits` (Task 5).
5. Hostile helper input (`ids-enable 'wlan0;id'`, `tor-enable ../x`, `mac-random yes`, `undo all`): refused with `@@ERROR`. → helper_tests.sh cases (Task 3).

---

### Task 1: Commit outstanding work in the outside projects

**Files:** none in OmaCraft.

- [ ] Commit uncommitted work in `~/Projects/hyprsec`, `~/Work/omacraft-burn`, `~/Projects/alienflare` (each its own message; these repos have no remote).
- [ ] Verify `git -C <repo> status --short` is empty for each.

### Task 2: Components in `plugins/<id>/`, `omabar16` → `omacraft.bar`

**Files:**
- Move: `plugins/<short>/` → `plugins/omacraft.<short>/` (agentdock animations burn folders hyprcraft hyprvyzr lock omascii rektify rofioma studio wallpicker); `plugins/omabar16/` → `plugins/omacraft.bar/`
- Refresh from live sources first (last sync): agentdock, burn, studio, omascii, hyprcraft, hyprvyzr, omabar16, animations
- Modify: `plugins/omacraft.bar/**` (manifest id, IPC target, data dir `~/.config/omarchy/omacraft.bar`), `plugins/omacraft.studio/**` references, `src/bar.{h,cpp}`, `src/themesync.cpp`, `src/plugins.cpp`, `src/main.cpp`, `src/Bar*.qml`, `src/BarStyle.js`, `src/Main.qml`, `src/omadamn/view.cpp`, `src/data/bar-extras.json`, `bin/stage`, `bin/release`, README, tests
- Create: `src/barmigration.{h,cpp}`
- Delete: `bin/sync-plugins`

**Interfaces:**
- Produces: `bool BarMigration::run(const QString &home)` — once: moves `~/.config/omarchy/omabar16` data to `~/.config/omarchy/omacraft.bar` (symlink left at old path), rewrites `"id": "omabar16"` → `"omacraft.bar"` in `shell.json` (backup `shell.json.bak.omacraft-bar`), repoints a `~/.config/omarchy/plugins/omabar16` link/dir to `omacraft.bar`. Returns true if it changed anything. Called at startup in `main.cpp` before `Plugins`.
- Produces: `Plugins::sourcePath(id)` falls back to `<repo>/plugins/<id>` when running from a build tree (dev), else `/usr/share/omacraft/plugins/<id>`.

- [ ] Test `barMigrationRewritesShellJsonOnce`: fake home with shell.json `{"bar":{"id":"omabar16"}}` and `~/.config/omarchy/omabar16/themes.json`; `run()` → true, shell.json id `omacraft.bar`, `omacraft.bar/themes.json` exists, old path resolves; second `run()` → false.
- [ ] Implement, rename, sweep references (`grep -rn omabar16` returns only migration code, changelog-style notes and tests).
- [ ] `bin/build && bin/test` pass; commit.

### Task 3: REKTify becomes OmaCraft's own

**Files:**
- Modify: `src/rektify/*` (drop "Copied from REKTify" headers; keep `rk_` names), `src/rektify/rektify.pri` (no longer generated)
- Move in: hyprsec `helper/` → `packaging/helpers/rektify/` (with `ids/`), `scanner/server.cjs` → `packaging/helpers/rektify/scanner/`, `wazuh/` → `packaging/rektify-wazuh/`, `bin/rektify-wazuh` → `bin/omacraft-wazuh`, `tests/helper_tests.sh` → `tests/rektify_helper_tests.sh`, hyprsec's C++ suite merged into `tests/rektify_tests.cpp`
- Modify: `src/rektifyhost.{h,cpp}` (`kLibDir = "/usr/lib/omacraft/rektify"`, no package check beyond helper present), `packaging/helpers/io.github.sk33m.omacraft.helpers.policy` (action `io.github.sk33m.omacraft.rektify` for the new path), `bin/stage`, `bin/test`, both PKGBUILDs (optdepends from REKTify's list), README, THIRD-PARTY-NOTICES
- Delete: `bin/sync-rektify`, `rektifyCopiesMatchRektify` test

- [ ] Helper tests (Review Focus 5) for new verbs refusing bad args and refusing without root.
- [ ] `bin/build && bin/test` (C++ + both shell suites) pass; commit.

### Task 4: AlienFlare copies become OmaCraft's own

- [ ] Remove the "copy of AlienFlare / integrate" notes and any equality test; README says Key Lights is OmaCraft code. Build/test; commit.

### Task 5: REKTify IDS (Suricata + sentinel + alerts)

**Files:**
- Create: `src/rektify/rk_idsengine.{h,cpp}` (pure parsing/detection + `IdsWatch` daemon), `src/rektify/rk_ids.{h,cpp}` (GUI controller), `src/rektify/IdsView.qml`, `packaging/helpers/rektify/ids/suricata.yaml`, `packaging/systemd/omacraft-ids.service`, `packaging/systemd/omacraft-rektify-watch.service` (user)
- Modify: `src/rektify/NetworkPane.qml` (tab `ids`), `src/rektify/rk_backend.{h,cpp}` (`systemTask`), `src/rektifyhost.*` (context `ids`), `src/main.cpp` (`omacraft rektify-watch`)

**Interfaces:**
- `IdsEngine::Alert {QDateTime time; QString severity /*critical|high|medium|low*/, engine /*suricata|sentinel*/, title, detail, src, dst, key;}`
- `std::optional<Alert> IdsEngine::parseEve(const QByteArray &line)`; `QList<ArpEntry> parseArp(QString)`; `QString defaultGateway(QString routeText)`; `QList<Alert> arpAlerts(prev, cur, gatewayIp)`; `QList<Listener> parseProcNet(QString, QString proto)`; `std::optional<FwDrop> parseKernelDrop(QString line)`; class `ScanDetector { std::optional<Alert> add(const FwDrop&, QDateTime now); }` (≥15 distinct ports from one SRC in 60 s → high, once per 10 min); class `AlertGate { bool allow(const Alert&, QDateTime now); }` (same key once per 10 min, ≤6 per minute).
- `Backend::systemTask(QString verb, QString arg)` allowlist: ids-enable(iface) ids-disable ids-update-rules tor-enable(client) tor-disable mac-random(stable|random|off) undo(ids|tor|mac); emits `operationFinished("task-"+verb, ok)`.
- `Ids` QML API: props `suricataInstalled, aurHelper, serviceActive, iface, rulesAt, watchActive, alerts, counts, settings, helperReady`; invokables `refresh(), setMonitoring(bool), enableSuricata(iface), disableSuricata(), updateRules(), installSuricata(), testAlert(), setSetting(key, value), clearAlerts()`.
- Alert log `~/.local/state/omacraft/rektify/ids-alerts.jsonl` (0600, capped 2000 lines); settings `~/.config/omacraft/rektify-ids.json`.

- [ ] Tests: `eveAlertParses`, `arpSpoofingRaisesCritical`, `gatewayFromProcRoute`, `newListenerRaisesAlert`, `portScanDetected`, `alertGateDedupesAndRateLimits`, `idsReportsMissingSuricata`.
- [ ] Build/test; offscreen screenshot of the IDS tab; commit.

### Task 6: Privacy guide (Tor, proxychains4, torsocks, MAC, leak checks)

**Files:** Create `src/rektify/rk_privacy.{h,cpp}`, `src/rektify/PrivacyView.qml`; modify NetworkPane (tab `privacy`), RektifyHost (context `privacy`).

**Interfaces:** `static QString Privacy::proxychainsConfig(const QVariantMap &o)` (keys chain strict|dynamic, proxyDns bool, host, port); `QString Privacy::installProxychains(content)` writes only `~/.proxychains/proxychains.conf`; `void verifyTor()` (curl via socks5h 127.0.0.1:9050 to check.torproject.org/api/ip) → `torCheck {isTor, ip, error}`; props `tools, torActive, socksOpen, macMode, nameservers`.

- [ ] Tests: `proxychainsConfigIsStrictWithProxyDns`, `proxychainsInstallOnlyWritesItsPath`. Build/test; screenshot; commit.

### Task 7: Presets, health check, suggestions

- [ ] `rk_portscanner.cpp`: presets router, web, files, remote, iot, databases, mail (+ ssl-dh-params, ssl-known-key in tls), `group` field; target `gateway`. Test `nmapPresetScriptsAreSafe` (each script in script.db with `safe`, when nmap present).
- [ ] `rk_netdiag.{h,cpp}` + card in ScanView: link, gateway ping, internet ping, DNS lookup, captive portal (`http://ping.archlinux.org/nm-check.txt`), path MTU. Tests `pingOutputParses`, `tracepathPmtuParses`.
- [ ] RulesView: best-practice card + per-rule placeholder suggestions. IsolationView: `Isolation::suggest(name, slug, categories)` → placeholders/“suggested” marks. Test `isolationSuggestsPerApp` (firefox: network on, home none, writable placeholder `~/Downloads`; evince: network off).
- [ ] Build/test; screenshots; commit.

### Task 8: OmaCraft skill, archive, live links, push

- [ ] `.claude/skills/omacraft/SKILL.md` + `references/components.md`, `references/rektify.md`; update `~/.claude/skills/hyprstack` map to point at it.
- [ ] Repoint `~/.config/omarchy/plugins/omacraft.*` links at `~/Work/omacraft/plugins/<id>`; move absorbed projects to `~/Archive/omacraft-absorbed-2026-12-16/` with a README.
- [ ] Review remaining untracked files (`.codex/`, `workspace/`, `omarchy-alienfx-plugin/`) before committing; commit; push `dev-build`.
