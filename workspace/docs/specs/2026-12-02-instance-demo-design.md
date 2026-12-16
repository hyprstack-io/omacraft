# instance.reqt.net: OmaCraft live demo on Omarchy

Status: for approval (builder-checked) · 2026-12-02

## Intent

Anyone who opens `https://instance.reqt.net` can press one button and, within
seconds, be using their own fresh Omarchy Linux desktop (Arch + Hyprland +
omarchy-shell, default look of a new install) with OmaCraft installed and
open, streamed into the browser tab. They try OmaCraft's pages and plugins on a
real distro, then close the tab and the machine is destroyed.

The working reference for flow and feel is tryomarchy.dev: a one-button landing
page, a short bot check (Turnstile there; proof-of-work here), a per-visitor machine, a session timer that can be
extended while the tab is open, honest limits ("no GPU, no audio"), and
Tokyo Night styling. We match the *flow*, not its code or its branding.

## Goals

- One click from the landing page to a live desktop; no account, no install.
- The desktop looks like a fresh Omarchy 4 install (default theme, bar,
  launcher, keybindings) with OmaCraft open on first frame.
- Each visitor gets a brand-new container; nothing survives the session.
- The container image is built by GitHub Actions and published to
  `ghcr.io/hyprstack-io/omacraft-instance`; the VPS only pulls it.
- Security is the first requirement: every visitor is assumed hostile.

## Non-goals

- Kasm Workspaces (rejected, see Approaches).
- GPU rendering, blur/animations at full quality, audio, mobile/touch.
- Persistence, accounts, file upload/download, clipboard sync to the host.
- OmaCraft features that need root (Plymouth, SDDM, OmaBuilds, key lights,
  anything going through the pkexec helpers) — shown as unavailable.

## Anti-goals (failure even if it "works")

- A visitor reaching the VPS host, another visitor's session, the Docker/Podman
  API, or the open internet from inside the desktop.
- The demo starving the services already on the VPS (`hyprvyzr`, `audio`).
- The page passing itself off as Omarchy or as tryomarchy.dev. It is an
  OmaCraft demo, says "not affiliated with Omarchy", and credits the idea.
- Secrets (the proof-of-work HMAC key, SSH keys, GitHub tokens) in the repo, image or logs.

## Constraints

- **VPS**: Hostinger KVM 2, id 1790050, `srv1790050.hstgr.cloud`,
  `2.25.72.67` / `2a02:4780:75:423c::1`, 2 vCPU, 8 GB RAM, 100 GB disk,
  Ubuntu 26.04. Already serves `hyprvyzr.reqt.net` and `audio.reqt.net`.
- **Capacity**: CPU-rendered Hyprland + Quickshell + OmaCraft ≈ 1 vCPU and
  1.5–2 GB per session, so **2 concurrent sessions**, then a queue. Both
  numbers are config, so a bigger VPS just raises them.
- **DNS**: `reqt.net` is in Hostinger DNS. Add `instance` A → `2.25.72.67`
  and AAAA → `2a02:4780:75:423c::1` (same pattern as `hyprvyzr`).
- **Omarchy packaging**: Omarchy 4 is pacman packages from
  `https://pkgs.omarchy.org/edge/$arch` signed by `omarchy-keyring`. The
  `omarchy-dev` package depends on boot/hardware packages (`limine`,
  `limine-snapper-sync`, `snapper`, `sddm`) that make no sense in a container.
- **Hyprland 0.56 / aquamarine 0.16** has a headless backend
  (`HEADLESS-n` outputs). Running it plus Quickshell on Mesa llvmpipe with no
  `/dev/dri` is the riskiest unknown and is proven by a spike first.

## Approaches

| | How | Trade-off |
|---|---|---|
| **A. Own launcher (chosen)** | Landing page + small broker on the VPS start one hardened container per visitor from a GHCR image; Hyprland runs headless and is streamed with wayvnc → noVNC over a WebSocket | Matches the reference flow; light enough for 2 sessions; we own the broker code |
| B. Kasm Workspaces CE on the VPS | Kasm control plane + an Arch/Omarchy Kasm image | Kasm itself needs ~2 vCPU/4 GB, leaving ~1 session; visitors land on Kasm's login/dashboard; Hyprland must nest inside Kasm's X11 desktop |
| C. Reference's exact stack (H.264 over WebSocket + WebCodecs) | Custom encoder inside the container | Best image quality per byte, but a custom encoder/decoder pair is far more code; kept as a later upgrade of A's transport |

The user picked **A**.

## Design

### 1. Repository

`workspace/` becomes its own git repo, pushed to a new public repo
`hyprstack-io/omacraft-instance` (the main OmaCraft repo ignores
`workspace/`). Layout:

```
image/        Containerfile, rootfs overlay, session entrypoint
broker/       Go service (stdlib only) + embedded web assets
web/          landing page, session page, vendored noVNC
deploy/       systemd units, Caddy/nginx site, podman network, VPS setup script
.github/      build-scan-sign-publish workflow
docs/specs/   this document
```

### 2. The desktop image (`ghcr.io/hyprstack-io/omacraft-instance`)

- Base `archlinux:base` pinned **by digest**; rebuilt weekly and on tag.
- *Package pinning (builder's-check answer, my call):* Omarchy packages
  come from `edge` at build time, so the demo is "a fresh install today", but
  **CI only publishes an image that passes a smoke test** (boots headless,
  shell and OmaCraft start, screenshot is not blank, OmaCraft logs no QML
  errors). A bad Omarchy week means no new image, never a broken demo. The
  installed package list is saved in the image and the release notes.
- Adds the Omarchy repo and keyring; installs Hyprland, Quickshell,
  omarchy-shell and the Omarchy defaults (theme, configs, bar, launcher,
  keybindings). The boot/hardware dependencies are satisfied with an empty
  local stub package (`omarchy-container-stubs`, `provides=` those names) so no
  bootloader, snapshot or display-manager software is installed.
- Installs OmaCraft built in CI from a pinned OmaCraft **commit** (same
  PKGBUILD as the AUR release) and enables its plugins as a fresh user would.
  *(My call:)* the first demo pins today's `main`; the demo-state change
  below goes into OmaCraft as a normal commit and ships in the next release
  (v0.3.1), and the image moves to that tag. The image never patches
  OmaCraft itself.
- Installs `wayvnc` and Mesa (llvmpipe). No sshd, no sudo, no polkit, no pkexec;
  every setuid/setgid bit is stripped at build time and the build fails if any
  remain.
- Runs as user `omarchy` (uid 1000) with a pre-seeded home in the image; at
  start it is copied into a tmpfs so the image stays read-only.
- Entrypoint (`tini` as PID 1) starts Hyprland headless with software
  rendering at the size the visitor's window asked for (clamped to
  1280×720…2560×1440), waits for the shell, opens OmaCraft, then starts
  wayvnc listening **on a WebSocket on the container's internal network
  only**, with a per-session password the broker passes in.
- Hyprland config tweaks for CPU rendering: blur and animations off (as the
  reference), everything else Omarchy default. Alt and ⌘ act as Super, since
  browsers eat the Windows key.
- OmaCraft: pages needing the root helpers show the existing "not available"
  state when `pkexec` is absent; pages needing the network (Market, Wallhaven)
  show "offline in the demo". This may need a small OmaCraft change, made in
  the OmaCraft repo.

### 3. The broker (`broker/`, Go, standard library only)

Single static binary. It runs **itself in a container** under rootless
Podman as the dedicated unprivileged host user `omainstance`, with that user's
Podman REST socket mounted in (the only mount in the system; it grants no more
than `omainstance` already has). It publishes one port, `127.0.0.1:8090`, to
the host reverse proxy. It never runs a shell; every container option is a
fixed JSON field.

*Networking (builder's-check answer, my call):* each session gets **its own
`--internal` Podman network** (`omai-<id>`), created at launch and removed at
end. The broker container joins that network for the session's life and
proxies `/ws` to `wayvnc` at the session's address on it. Sessions never share
a network, so session A cannot reach session B, and no session has a route to
the host or the internet. The broker is the only process that can reach a
session.

HTTP API (all JSON, same-origin, behind TLS):

| Method & path | Does |
|---|---|
| `GET /` | landing page |
| `GET /api/challenge` | issues a proof-of-work challenge: random nonce + difficulty + expiry, HMAC-signed so the broker keeps no state; single use |
| `POST /api/launch` | body `{challenge, solution, width, height}`; verifies the proof-of-work (signature, expiry, not reused, hash meets difficulty), enforces one session per client (IP + cookie), then starts a container or enqueues. Sets an `HttpOnly; Secure; SameSite=Strict` session cookie holding a 256-bit random id |
| `GET /api/status` | `queued(position)` / `starting` / `ready(expiresAt)` / `ended(reason)` |
| `POST /api/extend` | adds 15 min while the tab is open, up to a hard cap of 60 min total |
| `POST /api/end` | stops the session now |
| `GET /ws` | WebSocket, cookie-authenticated, reverse-proxied to that session's wayvnc; the only path into a container |

Lifecycle: 15-minute session, extendable; ended on expiry, on `end`, after 2
minutes with no WebSocket connected, or at the 60-minute cap. Containers run
with `--rm` and are also force-killed by a reaper every 30 s, so a crash
of the broker cannot leave sessions running. Limits: `MAX_SESSIONS=2`,
`MAX_QUEUE=20`, per-IP launch rate limit. All are environment config.

### 4. Container hardening (per session)

- Rootless Podman (user namespaces: container root ≠ host root), plus
  `--cap-drop=ALL`, `--security-opt=no-new-privileges`, default seccomp,
  `--read-only` rootfs with size-capped tmpfs for `/home/omarchy`, `/tmp`,
  `/run`.
- `--memory=2g --memory-swap=2g --cpus=1 --pids-limit=512`, no devices, no
  host mounts, no host network, no IPC/PID namespace sharing.
- Attached only to its own per-session `--internal` Podman network:
  **no route to the internet, the host or other sessions**; the broker is the
  only peer.
- gVisor (`runsc`) as the runtime if the spike shows Hyprland works under it
  (extra kernel isolation); otherwise documented as not used and why.
- *Resources (builder's-check answer, my call):* no hard CPU cap that
  would starve the desktop; instead the demo's systemd slice gets a **low
  `CPUWeight`** (the existing services win any contention) and a hard
  **memory cap of 5 GB** (sessions `--memory=2g`, broker 256 MB). Before
  launch we measure what `hyprvyzr` and `audio` use; if 2 sessions plus them
  don't fit, `MAX_SESSIONS` drops to 1 and the landing page reads its number
  from the broker, so the text is never wrong.

### 5. Web front end (`web/`)

- **Landing**: OmaCraft-branded, Omarchy's default Tokyo Night palette,
  JetBrains Mono, a terminal-prompt headline, one **Boot** button, a real
  screenshot of the demo desktop, the keybinding list, "How it works" and
  honest limits (CPU-rendered, no audio, desktop browsers, 2 at a time), and
  "Not affiliated with Omarchy" with a credit to tryomarchy.dev for the idea.
- **Session view**: full-window noVNC canvas sized to the window, a slim top
  strip with the countdown, **Extend** and **End**, queue position while
  waiting, and finished states for ended / full / error / unsupported browser.
- noVNC vendored at a pinned release (MPL-2.0), recorded in
  `THIRD-PARTY-NOTICES.md`. No third-party analytics.
- **Bot check (user's choice): self-hosted proof-of-work.** No third party.
  The page solves a SHA-256 puzzle in a Web Worker (target ~1–2 s on a
  laptop) while the Boot button shows progress; difficulty is config and
  rises automatically while the queue is full. It sits alongside the per-IP
  limit and the session cap, which remain the real backstop.
- Strict CSP (`default-src 'self'`, `worker-src 'self'`, no third-party
  origins at all), HSTS,
  `frame-ancestors 'none'`, `Referrer-Policy: no-referrer`.

### 6. Edge, DNS and the VPS

- DNS: `instance` A/AAAA records via Hostinger DNS.
- TLS and reverse proxy: reuse whatever already fronts `hyprvyzr` on the VPS
  (Caddy or nginx), adding one site for `instance.reqt.net` → broker on
  `127.0.0.1`. Let's Encrypt certificate.
- **Scope on the VPS (user's choice): demo pieces only.** We add the
  `omainstance` user, rootless Podman (plus gVisor if used), the broker's
  systemd user unit with lingering, and one site in the existing reverse
  proxy. Nothing `hyprvyzr` or `audio` rely on is changed: no firewall,
  SSH or update-policy edits. Every change is listed in `deploy/` and has an
  uninstall script. Instead, the builder inspects the host read-only and
  writes a **hardening report** (open ports, SSH settings, update status,
  what each listening service is) with recommended changes for the user to
  approve separately.
- The image is **public** on GHCR (it holds nothing secret), so the VPS
  needs no pull credentials. The bot-check secret lives in a `0600` env file
  outside the repo.

### 7. Supply chain (GitHub)

- Workflow builds on push to `main`, on tags and weekly; actions pinned by
  commit SHA; least-privilege `permissions:`.
- Image scanned (Trivy) and fails on critical CVEs; SBOM attached; signed
  keyless with cosign. The VPS pulls by digest and verifies the signature
  before a new image is used.

### 8. Verification

- Spike first: headless Hyprland + omarchy-shell + OmaCraft on llvmpipe in a
  rootless container, screenshot via wayvnc, then the same under gVisor.
  *Pass bar (my call):* desktop visible ≤ 20 s after launch; typing and
  window moves ≥ 15 fps at 1920×1080 through noVNC; ≤ 1 vCPU average and
  ≤ 2 GB while using OmaCraft. **If it fails, building stops** and the user
  gets the measured numbers and the options (smaller resolution, 1 session,
  bigger VPS, nested compositor) to choose from.
- Broker unit tests (queue, limits, expiry, cookie auth, proof-of-work: bad, expired, replayed, too easy)
  and an integration test that launches a real container locally.
- Hardening checks run against a live session container: no egress, no host
  reach, no setuid files, caps empty, non-root, read-only rootfs.
- Landing and session pages screenshotted headless at 1× and 2×.
- Live test on the VPS, reported honestly (what was clicked, what wasn't).

## Left to the builder

- The exact Omarchy package set and stub-package contents.
- The headless start sequence (env vars, output creation) found in the spike.
- Which reverse proxy the VPS already runs, and fitting into it.
- noVNC and wayvnc versions; Go version.
