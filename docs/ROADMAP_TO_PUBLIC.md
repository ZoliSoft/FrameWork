# Roadmap to public

**Updated:** 2026-11-25. The initial public release targets Linux and Steam Frame. Windows
follows separately. Earlier decisions are recorded as D-036 and D-037 in the
[master roadmap](FrameWork_Master_Roadmap_v0.6.md).

## What launches

| For | File | Contains |
|---|---|---|
| Linux, x86-64, glibc 2.35 or newer | `FrameWork-PC.AppImage` | PC app, companion service and prebuilt Monitors helper. Installs into the user's home folder. |
| Steam Frame | `FrameWork-Frame.run` | FrameWork for the headset, installed on the Frame itself |
| Windows 10 and 11, 64-bit, later release | `FrameWork-PC-Setup.exe` | PC app, companion service, Monitors, optional virtual display driver |

- **Windows follow-up:** bring over Monitors and the shared companion features.
- **Bundled runtimes:** PC installers bring Python and Qt.
- **Both PC installers carry the Frame package,** so the PC app can still set up the Frame.
- GPL-3.0-or-later, free, unsigned installers with published SHA-256 checksums, no telemetry.

**Launch version (proposed):** v1.2.0, after `-beta.N` releases on `dev`.

## Where things stand

| Stage | State |
|---|---|
| 1. Portable base | **Done**, committed on `dev` |
| 2. Transfers, updates and first connection | In progress |
| 3. Installers | In progress |
| 4. Windows Monitors | Not started |
| 5. Testing | In progress with 3 of 108 acceptance checks passed |
| 6. Public repository | Not started |
| 7. Launch | Not started |

Stages 2 to 4 depend on each other only where noted. Stage 6 can run alongside any of them, but the
repository opens only after its checks pass.

## Stage 1: Portable base (done)

- [x] One connection to the Frame for every request, with the older way for older Frames.
- [x] Companion service and PC app without Linux-only calls; its own certificate, no `openssl`.
- [x] Steam and SteamVR found on other distributions and in other Steam libraries.
- [x] Windows job in CI: the companion answers and the window opens on Windows Server 2025.
- [x] GPL-3.0-or-later license and third-party notices.

## Stage 2: Transfers, updates and first connection

The PC transfer queue and the splash and boot-video copy paths share resumable, checksum-verified
copies. Beta.5 includes guided connection and the release-file updater. First connection on a
clean Windows PC and a live transition through the installed app still need end-to-end verification.
Windows PC updates depend on the installer in Stage 3.

On 2026-11-25, a live two-way 12 MiB transfer to the Frame resumed after cancellation in both
directions and matched SHA-256 on both devices. The Frame reused a pinned TLS connection to the
PC companion, and the PC development app's control link reused one SSH process for three requests
to the Frame. A disposable beta.4 to beta.5 PC upgrade from GitHub preserved settings and pairing
and retained the previous version. With the repository private, the updater used its Git fallback.

The offscreen PC app test used live GitHub tags and verified separate Frame-only and PC-only
offers, dismissal and manual recheck, and the current release notes. It also exposed a race
when switching channels during a check. The local fix passed a repeat run, including a newer
Stable release offered to an older beta installation. The fix is pending a release.

- [ ] **File transfers** without rsync, the same on both platforms: resume, progress, the 20 MB/s
  limit while streaming, and checksums as today. The startup-video and splash copies too.
- [ ] **First connection, guided.** Today the user must have set a password on the Frame, enabled SSH
  and authorized a key themselves. The app should find the Frame, make its own key, ask once for the
  Frame's password to install it, show the Frame's host key to confirm, and explain Developer Mode.
- [ ] **Updates from GitHub release files** instead of `git` and `bash`: list releases, download,
  check the SHA-256, install, and roll back on failure. Stable and Beta channels stay.
- [ ] **Frame updates over HTTPS** from the same release files. The key section and key generation
  are removed from the apps. Already provisioned private-beta installs can still use Git.
  Verify anonymous downloads after opening the repository.
- [x] **Transition beta:** v1.1.1-beta.5 is published and discoverable by the tag-based updater.
  The in-app migration from an existing installation still needs a live test.

**Done when:** a PC with no git, rsync, bash or openssl connects to a Frame, transfers files,
installs FrameWork on the Frame and updates itself.

## Stage 3: Installers

Built by CI from a tag and attached to the GitHub release as a draft, with `SHA256SUMS`.

- [x] **Frame `.run`:** the release builder bundles the Frame archive, checks its SHA-256 before
  extraction, and runs the existing installer with its readiness check and rollback. On
  2026-11-25, v1.1.1-beta.5 installed on a Steam Frame after uninstall with settings retained.
  The native helpers built, both Steam injections passed, and the owner saw the Panel in the
  headset. See [U-02 in the acceptance results](ACCEPTANCE_RESULTS.md).
- [x] **Linux AppImage build:** bundles Python and Qt and installs the two user services and the
  launcher entry. The installer reuses existing settings and pairing.
- [x] **Monitors helper for Linux, prebuilt** in the bundle, so no compiler is needed.
- [ ] **Windows installer:** per-user app, start at sign-in, firewall rule for TCP 47621 (private
  networks only), Start menu entry and icon in the theme's colours where Windows allows it.
- [ ] **Uninstallers for both PCs** (there is none for the PC today): services, sign-in entry,
  firewall rule, SteamVR registration, driver; settings kept unless asked.
- [ ] **License files inside each bundle** (Python, Qt, PySide6, OpenVR, the driver), Qt left
  replaceable as the LGPL asks, and the matching source named.
- [ ] **Install pages** say that the files are unsigned, what SmartScreen shows, and how to check a
  SHA-256.

**Done when:** each file installs, updates, rolls back and uninstalls on a clean machine.

## Stage 4: Windows Monitors

- [ ] **Capture real displays** (Windows Graphics Capture) into the same overlays as on Linux.
- [ ] **Input:** pointer, buttons, scrolling and keyboard to the right display, at any scaling.
- [ ] **The helper's control channel** (a named pipe), so layouts, docking, themes and the Frame's
  Monitors page work unchanged.
- [ ] **SteamVR registration and autostart,** done offline as on Linux, one connection per session.
- [ ] **Resolutions** for real and virtual displays through Windows' display settings.
- [ ] **Virtual displays** with Virtual Display Driver (optional in the installer):
  - pinned version, checked by SHA-256, its license included;
  - off while no virtual monitor is in use, with a one-click uninstall;
  - layouts survive the restart of all virtual displays when their number changes;
  - the GPU-driver-update black screen warning shown before it is installed.

**Done when:** every row of the Monitors acceptance area passes on Windows and on Linux.

**Risks:** this is the largest piece and the only one that can hold up the launch. The driver must be
tried on the user's PC early, since its signature has only been read, not installed. If it does not
hold up, the choice is to launch with real displays only on Windows or to wait.

## Stage 5: Testing

Each result is recorded with `tools/acceptance.py` (date and build).

- [ ] **Launch blockers chosen** from the 108 checks. Proposed: all of Updates (U), Panel (P), Monitors
  (M), PC companion (D), Persistence (R) and Performance (Q); for the other areas, the checks
  that cover losing data, being stuck in VR, or a setting that does not restore.
- [ ] **New checks** written for the three installers, the first connection and Windows Monitors.
- [ ] **Clean machines:** Windows 10, Windows 11, CachyOS, Ubuntu 22.04 and 24.04, Debian 12, Fedora
  (current), and SteamOS on the Frame after a factory-style clean install of FrameWork.
- [ ] **GPUs:** NVIDIA and AMD on both platforms, at least for Monitors.
- [ ] **Desktops on Linux:** KDE Plasma in full; GNOME for everything but Monitors' extras, with
  what does not work written down.
- [ ] **A week of daily use** on the release candidate, on Windows and on Linux, with no crash of
  SteamVR, the game stream or FrameWork.
- [ ] **A few outside testers** on the Beta channel, with at least one who never used FrameWork.

## Stage 6: Public repository

Checked on 2026-11-24: no private keys or GitHub tokens in the history, and every commit uses the
GitHub no-reply address. Left to do:

- [ ] **Remove personal details** from the tree: a real PC's name in three tests (and its stream id in one), a
  home-folder path in `docs/history`, and real-looking private network addresses in three more tests.
- [ ] **Look at both screenshots** in `docs/history/reviews` for anything personal.
- [ ] **Decide about `docs/history`:** its dated working notes. Proposed: keep them out of the public
  tree. They stay readable in the git history unless it is rewritten.
- [ ] **Decide about the history:** publish all commits (proposed, since the scan found no secrets)
  or start the public repository from a single commit.
- [ ] **Public documentation:** the [README](../README.md) and [User Guide](User_Guide.md) cover
  the available installs, first connection, controls, configuration and recovery. The screenshots
  use the live Frame configuration with private details covered. The Linux AppImage instructions
  are in place. Add Windows instructions for its release.
- [ ] **CONTRIBUTING, SECURITY and issue forms** (version, platform, GPU, SteamVR version, log).
- [ ] **A privacy note:** what FrameWork stores, that it talks only to the user's own PC and Frame
  and to GitHub for updates.
- [ ] **Names and marks:** "not affiliated with Valve" in the README, the About text and the installers;
  no Valve artwork. Check that the name FrameWork is free to use.
- [ ] **GitHub settings:** protect `main` and the tags, require CI, private vulnerability reports, and
  pinned CI actions.
- [ ] **Security pass** over what listens or runs with rights: companion port 47621, pairing, the
  Frame's control socket, updates, the root Cooling controller, the driver install.

## Stage 7: Launch

- [ ] Release candidate on Beta; stages 5 and 6 complete.
- [ ] Repository made public, then anonymous download and update tried from outside.
- [ ] v1.2.0 tagged on `main`; CI's draft release checked (files, checksums, notes) and published.
- [ ] The Frame and both PCs updated from the previous release through the app.
- [ ] Announcement (user): what it is, requirements, known limits, where to report problems.
- [ ] First two weeks: issues looked at daily, fixes as v1.2.x, the previous release kept available.

## Who does what

| Claude | User | Both |
|---|---|---|
| Code, tests, CI and installers, documents, repository cleanup, security pass | Windows PC and headset sessions, the decisions below, opening the repository, the announcement | Release candidate, acceptance results, choosing launch blockers |

## Decisions needed

| Decision | Needed by | Proposal |
|---|---|---|
| Launch version | Stage 3 | v1.2.0 |
| Which acceptance checks block the launch | Stage 5 | As listed there |
| `docs/history` in the public tree | Stage 6 | Leave it out |
| Full git history or a fresh start | Stage 6 | Full history |
| What if virtual displays do not hold up on Windows | Stage 4 | Decide after the first driver test |
| Where to announce, and where help is given | Stage 7 | GitHub Issues and Discussions |

Decided: Windows and Linux together with Monitors, GPL-3.0-or-later, unsigned Windows installer, Virtual
Display Driver, three separate installers, Python and Qt bundled.

## Not in the launch

Release-built Frame helpers, an AUR or other distribution packages, Windows on ARM, macOS, code
signing, automatic capture repair on Windows, and everything parked in the master roadmap.

## Order of work

1. Stage 2: transfers, first connection, release-file updates.
2. Try the virtual display driver and screen capture on the Windows PC (stage 4's main unknowns).
3. Stage 3: Frame `.run`, then AppImage, then the Windows installer.
4. The rest of stage 4, delivered as betas.
5. Stages 5 and 6 side by side.
6. Stage 7.
