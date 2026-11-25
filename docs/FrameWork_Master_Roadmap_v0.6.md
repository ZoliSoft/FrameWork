# FrameWork master roadmap v0.6

**Updated:** 2026-11-20 (Pacific). Adopted by the user the same day (D-031–D-033).

**Baseline:** stable v1.0.29 on `main`; beta v1.0.30-beta.12 on `dev`, installed through the PC
app's updater. Tests: 67 suites (Python modules, JavaScript suites, static checks), all passing
in CI. Phases I-1 to I-4 are implemented; I-5 (acceptance) runs session by session.

**Supersedes:** [v0.5](history/FrameWork_Master_Roadmap_v0.5.md), which records the November
12–16 performance pass, the Phase 0–5 implementation pass and decisions D-016–D-030 in detail.
Those decisions stand; the Phase 0–6 product plan is carried forward below with its current status.

## How to read this roadmap

The words keep v0.5's meanings. **Implemented**: the source provides it, with tests. **Device
checked**: exercised on the Frame or PC. **Accepted**: the end-to-end headset check in
[ACCEPTANCE_TESTS.md](ACCEPTANCE_TESTS.md) passed and was recorded. Most of FrameWork is
implemented and device checked; little is accepted (see Phase I-5).

FrameWork is an unprivileged headset service with a native OpenVR panel, runtime Steam UI
integration, built-in modules and an optional PC companion. Module manifests are an allowlist,
not a sandbox: there is no third-party permission isolation, worker supervisor or marketplace,
and nothing here should imply one.

## Where FrameWork is now (v1.0.30-beta.12)

| Area | State |
|---|---|
| Surfaces | Panel (docked or free), Command Bar (detachable, its own settings), two Bracers (primary and secondary arm) with touch or laser input, edit-by-hand, and a 3D preview on the PC. The Visor (beta.7): Command Bar and Panel slots, clock and battery cards, following the head (hard by default), edges set in degrees to each wearer's view, items shown on a look (eye tracking, beta.8), interactive only after a button chord; its own Frame Controls tab on the PC with a map of the view (beta.9); free placement (PC map or in VR when unlocked) and per-module look zones (beta.10); eye tracking calibration (beta.11); the Visor's own Panel and a curved calibration (beta.12). FrameWork rests while the headset is in standby (beta.12). |
| Modules | Apps and folders, Cooling, Diagnostics, Devices, Customization, Tweaks, Controls (aux button, knocks, taps; replaced Frame Aux Shortcuts and KnockThru), Monitors (PC monitors and virtual displays while streaming), Command Bar items. |
| PC companion | Dashboard widgets, Utilities (files, clipboard, logs), Frame Controls (Panel, Command Bar and Bracer with a live VR preview), Settings, Tweaks; a light tray process and a window process that ends when closed (Keep Running in the Tray); the window opens where it was closed (KWin rule on KDE). TLS with a pinned certificate and kept connections between Frame and PC; rsync transfers with checksums, progress, cancel and resume. |
| Updates | Stable and Beta channels; Update Both or one device at a time, stages shown live, What's New. The Frame install is staged with rollback and reuses unchanged native helpers; the PC install snapshots and rolls back. |
| Code | `framework/server.py` with RPC areas in `framework/rpc/`; the PC window assembled from `pc/pc_gui/` (tray in `tray.py`); the panel script built from `modules/dock_folders/ui/` parts; the native overlay in `native/frame_overlay.cpp` plus `native/overlay/` parts. `tools/`: `run_tests.py`, `check_code.py`, `bump_version.py`, `screenshot_pc.py`, `acceptance.py`. |

## Improvement roadmap (adopted November 20)

From the November 20 review of the application and codebase. Each phase finishes before the next
starts, except that acceptance sessions (I-5) can run whenever the headset is free.

### Phase I-1: Safety net

Catch regressions before a tag reaches the devices.

| Item | Status |
|---|---|
| **CI** on every push to `dev`/`main` and every pull request: static checks, all Python suites (offscreen Qt, Python 3.14 as on both devices), all JavaScript suites. `.github/workflows/tests.yml` runs `tools/run_tests.py`, which is also how to run everything locally. Rule: tag a release only once CI is green for its commit. | Done: first run green on GitHub (November 20, 56 of 56). |
| **One command for versions:** `tools/bump_version.py X.Y.Z` writes all 16 copies (service, installer, PC companion, `release.json`, README, nine manifests); `tests/test_versions.py` fails if any disagree. The install tests no longer name versions. | Implemented. |
| **Static checks without new dependencies:** `tools/check_code.py` finds undefined names (from bytecode, so inside every function and lambda), unused imports (re-exports marked `# noqa: F401`) and scripts that do not parse. Run as `tests/test_code_checks.py`. It replaced ad hoc review scripts and removed 13 unused imports. | Implemented. |
| **Named tabs in the PC app:** `TAB_DASHBOARD` … `TAB_TWEAKS` and `SETTINGS_FRAMEWORK`/`SETTINGS_PC` replace 14 bare tab numbers; building the window fails loudly if a tab is not where its name says. | Implemented. |
| Optional later: OpenVR headers fetched in CI so the native overlay checks (`test_bracer`, `test_monitor_budget`) run there too; today they run only where the headers exist. | Open. |

### Phase I-2: Release and update

| Item | Status |
|---|---|
| **Release channels (D-032):** stable releases are `vX.Y.Z` tags on `main`, betas `vX.Y.Z-beta.N` on `dev`; Settings → PC Companion → Update Channel (Stable by default, or Beta; named Test in v1.0.29). A beta sorts before its stable release. Apps before v1.0.29 read plain tags only, so they never see betas. See [RELEASING.md](RELEASING.md). | Implemented; reaches installs with the first stable release that carries it (v1.0.29, from `main`). |
| **PC install with rollback:** `install-pc.sh` copies the installed files, service units and launcher entry first, and puts them back if any step fails (including the new tray not starting); the copy stays as `framework-pc.previous`. A snapshot rather than a `releases/` layout, because systemd, the launcher and SteamVR hold paths into the install folder. | Implemented. |
| **Update Both:** when both are out of date, one offer and one button: the Frame first, then the PC companion, whose restart comes last. If the PC part fails, Try Again redoes only it. | Implemented. |
| **What's New:** the update offer and Settings show the release notes sections newer than the installed version, read from the tag's `docs/RELEASE_NOTES.md` in the same fetch as its `release.json`. | Implemented. |

### Phase I-3: Systems

| Item | Notes |
|---|---|
| **Tray in its own process:** the tray stays running and the window (with its Qt WebEngine views) runs in a child process that exits when closed. | Implemented: `pc/pc_gui/tray.py` loads no web engine (62 MB against 528 MB for the old single-process tray, measured from source); `framework_gui.py --window` is the window. Closing it ends that process; with Keep Running in the Tray off, or no tray, it ends FrameWork PC. The exit-42 restart and the icon blinking on close are gone. |
| **Keep-alive between Frame and PC:** reuse TLS connections instead of opening one every 3–5 s. | Implemented: the PC server speaks HTTP/1.1 (error replies close their connection); the Frame keeps up to four pinned connections and reuses one within 10 s (the server closes idle ones at 15 s). A dropped kept connection is retried for reads, and for changes only when nothing was sent. Device checked on v1.0.30-test.1: the Frame held the same 3 connections for 30 s; its service went from 2.2% to 2.13% of a core (the handshakes were a small part of the idle cost). |
| **Native helpers without a compile each update (D-033, revised by D-034):** the Frame install reuses the installed release's overlay, Controls, timing and clipboard helpers while what they are built from is unchanged (sources, build commands, the Qt libraries they run against, recorded as `native/build-key`) and every library they link is present; otherwise it builds them as before. | Implemented: saves the ~20 s build on most updates and keeps installing after a SteamOS update removes g++, until native code changes. CI-built binaries wait for the repository going public (D-034). |

### Phase I-4: Structure and UX

| Item | Notes |
|---|---|
| **Visual checks in the repository:** the offscreen and on-display screenshot harness used in reviews moves to `tools/`, with a documented scratch configuration. | Implemented: `tools/screenshot_pc.py` (28 steps; a PNG and a JSON of page text, sideways overflow and the Bracer preview's button positions per step). The scratch configuration holds only the Frame address and the PC service token and is deleted afterwards; `tests/test_screenshot_tool.py` checks that. |
| **Split `tests/test_main_ui.mjs`** (2,556 lines) by area, with the fake DOM and fixtures in a shared helper. | Implemented: `test_ui_panel`, `test_ui_command_bar`, `test_ui_pc_controls`, `test_ui_bracer`, `test_ui_modules` with `tests/helpers/main_ui_dom.mjs`; the same 22 tests pass, and each file now passes alone (the Command Bar test had relied on a layout stub an earlier test installed). |
| **Readable panel script:** reformat each `ui/` part when it is next edited (lines up to 230 characters today); no repository-wide reformat. | Standing rule, applied with each edit. |
| **Flatten Bracer settings:** remove the third tab level (Fit → Body Fit / Handle / Saved Position; Buttons → Placement / Modules / Quick Actions) once the layout is accepted. | Waits on the Bracer session (B) of acceptance. |

### Phase I-5: Acceptance and documentation

| Item | Notes |
|---|---|
| **Headset acceptance sessions:** short scheduled sessions through [ACCEPTANCE_TESTS.md](ACCEPTANCE_TESTS.md), each result recorded with its date and build, so "hardware acceptance remains open" can be closed item by item. | Ready: the checklist is rewritten for v1.0.30 as twelve sessions (Updates, Panel, Folders, Command Bar, Bracer, Controls, Monitors, Theme, PC companion, Recovery, Cooling, Performance) of 93 numbered checks, absorbing v0.5's open list (curve resizing, module and dropdown response, splash at each text size, root Cooling, cold boot, updates and rollback, Bracer input and cost, Controls, Monitors). `tools/acceptance.py` records results in [ACCEPTANCE_RESULTS.md](ACCEPTANCE_RESULTS.md) and shows what is open. First result: Q-02 (idle cost) passed on v1.0.30-test.1. |
| **Keep this roadmap current:** update the status columns with each tagged release. | Standing rule. |

## Product phases (from v0.5, status November 20)

| Phase | Deliverable | Status |
|---|---|---|
| 0 | Stabilization: performance receipts, native panel and bar, root Cooling update, backups, cold boot, update and recovery. | Implemented; acceptance open (Phase I-5). |
| 1 | Bracer (wrist menu, D-025–D-027): buttons down the arm, module panel, text entry, two arms, edit by hand. | Implemented and in daily use; cost receipts and acceptance open. |
| 2 | PC companion and secure bridge: TLS with pinned certificate, verified resumable transfers, revocation, opt-in automatic repair. | Implemented (November 15); reconnect and degraded-link acceptance open. |
| 3 | Opt-in incident capture with review, redaction, export and a PC/Frame timeline. | Implemented; acceptance open. |
| 4 | Stock-limit performance profiles. | Implemented in the root controller; needs the root install, then per-profile benchmarks and a thermal soak. |
| 5 | Feature updates (D-028/D-029): knock passthrough and aux remapping (Controls), screenshot sync, multi-monitor while streaming (Monitors). | Controls and Monitors implemented and device checked; screenshot sync not started. |
| 6 | Overclocking: a written feasibility report only; any prototype needs a separate decision. | Not started. |
| 7 | Public launch (D-036): the PC Companion on Windows and Linux with the same features, Monitors included, from bundles that bring their own Python and Qt. | In progress. One connection to the Frame for every request (`pc/pc_gui/frame_link.py`, `frameworkctl.py rpc --stream`): implemented, checked against the Frame; a request takes about 15 ms (120 ms before). The companion service's and app's Linux-only parts have Windows counterparts (`pc/hostos.py`, `winproc.py`, `steam_windows.py`, `selfsigned.py`): implemented and tested on Windows in CI. Next, in order: file transfers and updates without rsync, git or bash; bundles built by CI; Windows Monitors (real displays, then virtual ones). Steps to launch: [ROADMAP_TO_PUBLIC.md](ROADMAP_TO_PUBLIC.md). |

Parked, unchanged from v0.5: workspace snapshots, advanced audio profiles, general media
management, broader environment customization, a module marketplace, MP4 conversion and immersive
startup playback.

## Decision record

D-016–D-030 are in [v0.5](history/FrameWork_Master_Roadmap_v0.5.md) and still apply.

- **D-031 (November 20, user direction):** The improvement roadmap above is adopted, Phase I-1
  (safety net) first. Product work continues alongside it.
- **D-032 (November 20, user direction):** Release channels: `main` is the stable channel, tags
  on `dev` are betas (first named test releases), and the PC app lets the user choose. Until I-2 is built, every
  numbered tag is offered to every install.
- **D-033 (November 20, user direction):** Native helpers are built for ARM64 and attached to
  GitHub releases, verified by hash, with the on-Frame build kept as the fallback.
- **D-034 (November 20, user direction):** While the repository is private, D-033 is replaced by
  reusing unchanged helpers on the Frame: release assets would need a GitHub API token the PC app
  does not hold (it fetches with git), and GitHub's ARM runners do not match SteamOS ARM's Qt
  6.10 WebEngine. Revisit CI-built binaries when the repository is made public.
- **D-035 (November 20, user direction):** The pre-release channel is named Beta (`-beta.N`);
  `v1.0.30-test.1` is the one bridge tag under its first name, Test.
- **D-036 (November 24, user direction):** The public launch is Windows and Linux together, at
  parity: bringing services together is the point of FrameWork, so Windows does not ship without
  Monitors. Both platforms bundle Python and Qt, and the PC app keeps one connection to the Frame
  (Windows' OpenSSH cannot share connections). The license, the Windows installer's
  signing and the virtual display driver: D-037.
- **D-037 (November 24, user direction):** FrameWork is licensed GPL-3.0-or-later. The Windows
  installer is not signed; the install page says so and each download has a SHA-256 checksum.
  Windows' virtual displays use Virtual Display Driver (MIT, signed by SignPath Foundation),
  shipped in the installer as an option, off while no virtual display is in use, with its own
  uninstall. (Changing the number of displays restarts all of them, and its authors warn of a
  black screen during GPU driver updates.)
