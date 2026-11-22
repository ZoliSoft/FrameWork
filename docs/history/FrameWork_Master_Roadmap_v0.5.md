# FrameWork master roadmap v0.5

**Updated:** 2026-11-15 (Pacific). Phase plan revised by the user on November 15 (D-028).

**Reviewed baseline:** `dev` at `3c1eaff` (v1.0.22 development source), live Frame SSH diagnostics and installed configuration, local PC installation, and local test results. See the [state review and validation receipt](STATE_REVIEW_2026-11-12.md). The November 9 dossier decisions carried forward below come from the previous roadmap; the original dossier was not re-reviewed.

**Release distinction:** `main` and the newest locally available release tag are v1.0.21. `release.json` declares Frame and PC versions 1.0.22 in `dev`; that alone does not establish a published release or completed hardware acceptance.

> Historical roadmap, superseded on November 20 by [v0.6](../FrameWork_Master_Roadmap_v0.6.md).

**Supersedes:** [v0.4](FrameWork_Master_Roadmap_v0.4.md). Its `0.x` release targets and pre-install assumptions are historical. This document remains the current roadmap at its existing path.

## How to read this roadmap

**Implemented** means the source provides the feature; test coverage and its limits are recorded separately. **Enabled** describes the inspected installation's saved configuration, not proof that every control works in the headset. **Device checked** means a specific behavior has been exercised on the Frame. **Acceptance pending** means the end-to-end headset, cold-boot, update, or performance gate is still open. **Research** is a question, not a promised capability. Individual features can have different statuses within one area.

FrameWork remains an unprivileged headset service with a native OpenVR panel, runtime Steam UI integration, built-in modules, and an optional PC companion. The built-in manifest allowlist and validated RPCs are real; the general worker supervisor, third-party permission sandbox, typed event bus, and module marketplace described in v0.4 are **not implemented**. The roadmap must not imply that manifest permission labels isolate code running under the same Unix user.

**Immediate release gate (November 12):** v1.0.21 restored native-panel installation by default when build dependencies exist; v1.0.22 adds further docking, detached-bar and resize work. The old fallback-only description is superseded. The Frame has the native helper running and the inspected runtime sources match this checkout, but this review did not visually accept the panel. Graphics initialization warnings are present in this boot's journal. Recheck steady visibility, move/resize, docking, keyboard and input over other apps, then measure the cost of keeping the helper warm. The installed root Cooling wrapper also differs from the current source and lacks the newer conflict helper. Controller-attached Quick Controls follows these stabilization and acceptance gates.

## Since the November 12 review

- **SteamVR crash trigger fixed (November 13):** FrameWork opened and closed a SteamVR connection for each settings read (about every 15 s on the PC). Each disconnect made VR Link destroy its swap textures, and one was followed by a GPU fault that took SteamVR down mid-game. Each side now holds one connection per SteamVR session (`framework/vrsettings.py`), and the PC reads status from SteamVR's settings files. Committed `eb50c83`.
- **PC Desktop, Library and Settings tabs (November 13):** Steam's update replaced the PC's two bar tabs with three; Dock/Folders recognises them. Committed `0b050ea`.
- **Laser on demand (November 14, headset-confirmed by the user):** FrameWork surfaces ask for SteamVR's laser only while a controller points at one of them (`LaserGate` in `native/frame_overlay.cpp`), so showing the wrist button, wrist panel, main panel or Control Bar no longer takes a game's input. Touch never takes the laser. This meets the wrist gate "one laser and no lost game input while it is shown". **Uncommitted**, together with the wrist menu work (D-026, D-027).

- **November 15, implementation pass (D-028), deployed to the Frame and PC, uncommitted:**
  - **Phase 0:** PC backup restore saves both devices' settings first and restores the Frame
    before the PC (all-or-none on the PC, with the Frame put back on failure). The native panel
    asks Qt for software rendering outright, which ends the `QRhiGles2` warnings. Qt WebEngine's
    GPU-vendor probe still logs two harmless Vulkan lines. `doctor` reports whether the helper
    runs. **Open:** root Cooling install (needs the user's sudo), and the headset and
    cold-boot checks.
  - **Phase 1:** text entry on the wrist panel through SteamVR's keyboard. **Open:** a headset
    check, and cost measured with the menu folded and open.
  - **Phase 2:** TLS with a pinned certificate for Frame-to-PC requests (verified live: the right
    pin works, a wrong pin never sends the token, plain HTTP from the network is refused). rsync
    transfers with progress, cancel and resume, SHA-256 verification and collision choices
    (verified live, 200 MB both ways, interrupted and resumed). Pair Again revokes the old
    token. Opt-in automatic capture repair with game, cooldown and daily guards and a
    post-check.
  - **Phase 3:** opt-in incident capture with a one-minute ring buffer, 30 s follow-up,
    redaction, limits, review, export and deletion, plus a PC/Frame timeline in Get Logs.
  - **Phase 4:** stock-limit performance profiles applied by the root controller, and the
    active profile recorded in `perf_suite.py`. **Open:** root install, then per-profile
    standalone benchmarks and thermal soak.
  - **Phase 5 exploration:** the user runs KnockThru 1.2.0 (MIT) and Frame Aux Shortcuts. The
    headset's `gpio-keys` (KEY_MACRO1, readable by the `input` group) carries the aux button. No
    IMU is exposed outside SteamVR's driver. SteamVR screenshots are under
    `userdata/<id>/760/remote/250820/screenshots`.
  - **Phase 5, items 1–2 built (November 15):** the Controls module (D-029). One native helper
    reads the aux button (keymap handed over, never grabbed) and SteamVR poses for knocks and
    headset taps; the service maps them to actions. Imports and retires Frame Aux Shortcuts and
    KnockThru reversibly. Tests: 22 Python, one Node page test, and the C++ detector tests run
    against KnockThru's recordings (`tools/fetch_knock_recordings.sh`). Installed and taken over
    on the Frame on November 15 (the preflight first caught Steam's CEF debugger forwarded to
    the LAN on 8081/8088; the user turned remote debugging off). Your mappings and the three knock
    calibrations carried over; both apps are stopped, nothing deleted. Idle load: helper 0.23% of
    one core and 17 MB, against 0.29% and 138 MB for the two apps. **Open:** acceptance in the
    headset, then removing the two apps once the user accepts.

## What is enabled now

Read-only SSH review on November 12 found FrameWork **v1.0.22 active**, main and bar injections **ready**, and configuration recovery **false**, on SteamOS **0.5.8**, build **20261106.6144341**, ARM64. No competing services or fan overrides were reported by `doctor`; Framey was inactive. These are a point-in-time receipt, not general compatibility acceptance.

| Inspected setting | Live Frame state | Fresh-install behavior / qualification |
|---|---|---|
| Built-in modules | Dock/Folders, Cooling, Diagnostics, Tweaks, Devices, Control Strip and Customization all enabled | All seven default enabled; individual controls still depend on hardware, Steam and companion availability. |
| Apps and consolidation | Two folders, nine assigned icons; consolidation and interface sounds on; Medium app icons | Consolidation defaults **off**; sounds default on. |
| Themes | HEV selected, Apply System-Wide on; no saved custom palettes | Classic is the default; system-wide recoloring is opt-in. |
| Panel and Control Bar | Saved panel attached to the window's right; navigation on the left; detached Control Bar docked across the window; Large clock and battery; Hide Migrated System Tools on | Saved placement is configuration evidence. Visibility, alignment and pointer hit mapping need an observed headset test. Omitted item switches mean shown. |
| Cooling | Custom selected; root wrapper service active; fan alarm 0 in the read-only sample | Stock is the default. Custom control requires the separately installed privileged wrapper. Its installed code is older than the checkout; do not mark the conflict-fallback update complete. |
| Content | Boot_Videos, Splash_Images and Logs under `~/Documents/FrameWork`; the saved transfer folder is the root itself | Default transfer folder is `Root/Transfer`. Current splash location is `Root/Splash_Images`, restored in v1.0.21. Backups are created under `Root/Backups` when used. |
| PC companion | Local capture service and GUI service active; four installed PC source files match the checkout and version is 1.0.22 | Running services and matching files do not prove all GUI interactions or the loaded process version. |

## Current application baseline

| Area | Current evidence | Open acceptance or gap |
|---|---|---|
| Core and navigation | `framework/server.py`, `framework/modules.py`, `framework/config.py`, `framework/overlay.py`: user service, seven allowlisted modules, atomic layout, native panel and dashboard fallback. Native helper is now prestarted while SteamVR runs and kept warm; the former 90-second idle shutdown is superseded. Tapping an open module tab collapses to the navigation rail; collapse state persists. | Cold first-open latency, suspend/resume, Steam update compatibility, controller focus, crash recovery and warm-helper resource cost remain acceptance gates. No general worker supervisor, permission sandbox or public SDK. |
| Dock and folders | `modules/dock_folders/`, `native/frame_overlay.cpp`: folders, saved program shortcuts, focus/close, optional consolidation and restoration. Dock follows window tilt/curvature, supports either side and taskbar-only streaming, adjustable gaps and rail side. Free panel and detached bar resize independently using page-pixel sizing and a padded canvas during movement. | Visually repeat flicker/overlap regression, left/right and streamed Desktop docking, Steam window movement/resizing, hit mapping at size extremes, saved placement, app actions and zero-loss unpatch. Native C++ rendering was inspected but not rebuilt or visually tested in this review. |
| Cooling and compatibility | `framework/cooling.py`, `framework/conflicts.py`, `framework/fan_probe.py`, `tools/cooling_controller.py`: monitoring, stock and custom curves, named save/select/remove profiles, ownership checks, optional root wrapper and stock fallback. The user service never writes the fan. Live root service is active and Custom is selected. | **Installed root wrapper is behind source:** `/var/lib/framework-cooling/controller.py` and `cooling.py` differ, and `conflicts.py` is absent. Update through the privileged installer, verify all three installed files, then test stock restore, conflict/fault fallback, reboot, sustained thermal behavior and watchdogs. No competing owner was detected today; unknown direct fan writers remain difficult to detect. |
| Startup and splash | `framework/customization.py`, `framework/steam_movies.py`, `framework/splash.py`: installed/owned/custom WebM catalog, separate download/preview/Set, bounded custom import and safe removal, readback/rollback. Logo and Background have individual Preview/Save/Remove pickers for validated 2048 × 2048 PNGs in `Root/Splash_Images`; desktop can copy eligible PC PNGs there. | Cold-boot playback/audio, shuffle/default restore, media failure, service restart and splash timing remain open. Metadata loading and setting readback receipts do not prove visible playback. MP4 conversion and immersive startup playback are future work/research. |
| Themes and appearance | Eight built-in themes, up to 20 custom palettes, shared colors, opt-in Steam/SteamVR recoloring, including window handles/buttons and selected menu/taskbar icons. `framework/vrsettings.py` adds allowlisted passthrough tint/content matching and Chaperone style/color/opacity/distance/height/floor controls under Customization. | Headset readability, keyboard/focus, high contrast, theme teardown and Steam-build compatibility remain gates. Appearance controls write SteamVR settings while SteamVR runs; verify actual visual effect and restore. These are not a compositor-wide theme or a global laser override. |
| Connection Health and Dashboard | `framework/connection.py`, `framework/diagnostics.py`, `framework/stream_indicator.py`: sourced Wi-Fi/stream/PC observations and history bounded to 300 events/24 hours. Steam link quality/loss/ping remains available without the details popup. PC Dashboard module widgets and direct actions are committed, including Cooling, Bluetooth, Capture Protection and clipboard. | No optional event-triggered capture, reviewed/redacted incident export, cross-device log timeline, shared typed telemetry registry or verified frame-time dashboard. Manual log ZIP retrieval already exists. Correlated events do not establish root cause. |
| Control Bar | `modules/control_strip/`, shared UI and native overlay: detachable bar with its own textures, saved width/pose and return control; dock above window or across it. Individually switchable clock, dock, Wi-Fi, Bluetooth, airplane, audio, room view, playspace, streaming, notifications and battery. Clock/battery corner tabs have S/M/L sizing. Volume/microphone sliders and mute use `framework/audio.py`; Steam notifications can be viewed/dismissed/marked read through `framework/notifications.py`. Streaming card shows links and start/confirmed stop. One card opens at a time. Migrated system controls and empty Quick Access are hidden when covered and restored when appropriate. | Test detached visibility, return/re-detach, sizes/curvature, card clicks, live audio, notification routes/confirmation, stream start/stop and native-control restoration. Per-action validation exists; general action registry and controller/head attachment do not. |
| Devices and Tweaks | `framework/devices.py`, `framework/radios.py`, `framework/vrsettings.py`: Bluetooth actions and VR-device listings, battery/power state, local eye-tracking settings and companion-backed PC VR Link settings. Streaming-only changes are gated in UI and server; last PC values remain read-only when offline. | Headset pairing/disconnect/error paths, source dropout, unsupported hardware, stream transitions and unavailable companion states need acceptance. Keep local versus PC setting ownership clear. |
| PC companion and utilities | `pc/framework_pc.py`, `pc/framework_gui.py`, `framework/desktop_rpc.py`, `framework/desktop_utilities.py`: Linux GUI/tray, capture status/protection, confirmed Steam/SteamVR restart and embedded Frame Controls. Dashboard/Utilities/Settings use a persistent twelve-column card grid. Palette and battery sync, manual two-way text clipboard, file browser/create/confirmed delete, two-way regular-file SCP (2 GiB/file, 20 selected files) and combined logs ZIP exist. Name collisions get a generated suffix. Root derives Transfer/Logs/Boot_Videos/Splash_Images. SSH multiplexing reuses a connection; hidden-window state polling is reduced to 30 seconds and widgets are not polled while hidden. | GUI and reboot/reconnect acceptance; transfer integrity, byte progress, cancellation/resume, explicit collision choices, partial-file handling and degraded-link backoff. Older Frame-to-PC bearer HTTP remains unencrypted. General automatic connectivity repair remains future work; manual restart/recovery already exists. |
| Installation and updates | `install.sh`, `pc/frame_install.py`, `pc/framework_gui.py`: preflight, activation checks and rollback, latest numbered tagged-source first install, SSH pairing and same-user private control socket. Separate Frame/PC version metadata, authenticated Git manifest retrieval, independent dismissible banners and step-progress dialogs; PC restart prompt after staging. | Test first install, each single-target update, mixed versions, private-repository auth failure, bad metadata, interrupted update, rollback and restart persistence. Byte progress/cancel and broader dependency/compatibility management remain open. Local tags alone are not proof of remote publication. |
| Configuration backups | `framework/backup.py`, Frame RPC/UI and PC Settings: Frame JSON backups under `Root/Backups` (newest 20 retained); confirmed restore validates layout/placement and saves the replaced Frame settings. PC ZIP includes its settings and reachable Frame settings, excludes pairing tokens and reports PC-only backup if Frame is unreachable. | Frame restore has local RPC coverage; full PC ZIP/restore workflow needs validation. PC settings are restored before Frame RPC and require PC restart; combined restore is not atomic across devices, and PC restore does not currently save the settings it replaces. Media assets and all live SteamVR appearance values are not a complete part of these settings backups. |
| Performance | Panel follow/resize changes and quieter PC networking exist; the native helper now stays warm rather than shutting down after idle. The November 9 boot delay included a pending Steam client update. | Measure first-open, idle memory/CPU/network, battery, boot and frame time with FrameWork disabled/enabled; compare standalone and PCVR. No benchmark proves a performance gain, stock clock profile or overclock method. |

## Current work: v1.0.22 stabilization

The source work is implemented on `dev`; the remaining immediate work is validation, recovery hardening and release readiness. No uncommitted application implementation was present at review start. The existing untracked customization handoff is historical context.

### Next pass: performance first (user direction, November 12 evening)

**Optimize FrameWork's interface and services before any further development or feature work** (D-024). The items below come before the numbered stabilization list and before the parity work.

**Status (November 12, late evening): implemented and deployed to the Frame and PC; headset acceptance open.**

- **P0: Idle load. Cause found and fixed in source.** The user observed about 25% CPU/GPU at the Steam Dashboard with the panel open, and above 50% while scrolling Diagnostics. Measured on the Frame: `frame_overlay` used 12% of a core with the panel open and untouched, and ~63% (plus ~17% in the page renderer) while the panel was in use. `perf` put ~85% of the helper's main thread in **SHA-1 over every full frame**, used only to detect unchanged frames. Each copy also duplicated the 4–8 MB frame first. The page was copied 4 times a second when idle and 20 times a second for 1.5 s after any controller event, including each laser movement. Fixes:
  - A fast 64-bit fingerprint replaces SHA-1, and the frame copy is gone.
  - Frames are copied only while something may change: 0.8 s after a click or scroll, 0.3 s after laser movement, and 0.35 s after the page reports a change. `native/panel.html` reports DOM changes, scrolling, transitions, image loads, playing video and running animations, once per painted frame. Otherwise the helper checks once every 2 s.
  - The event loop runs at ~10 Hz while the panel is closed.
  - Chromium flags enable composited scrolling and instant wheel scrolling (`--enable-prefer-compositing-to-lcd-text --disable-smooth-scrolling`).
  - The page skips re-rendering for polls and state pushes that carry nothing new, and batches background re-renders to one per frame.
  - The interface-sound audio stream is suspended when idle.
  
  **Receipt:** with the panel closed, the helper, renderer and service each measured 0% over 30 s. **Open:** open-panel idle and Diagnostics scrolling, and GPU/compositor time, need a headset receipt.
- **P0, second round (same evening).** The user measured about 30% CPU/GPU while scrolling Diagnostics after the first fix. Per-process sampling showed that this figure is mostly SteamVR and Steam:
  - With the panel open, the system used 19.6% of 8 cores. The largest users were XRService (~32% of a core), Steam's web helper (~22%) and vrcompositor (~13% CPU, 23% GPU). FrameWork's three processes together used ~15% of a core (~2% of the CPU), and the helper profiled at ~1.5% of a core when idle.
  - Chromium's CPU profiler on Steam's main and bar pages put FrameWork's injected scripts at 0.02% of a core per page.

  FrameWork's remaining cost is the interaction path, which was reduced further:
  - **Scroll input:** deltas are added up and passed to the page at most 20 times a second, so Chromium no longer repaints in software at the controller's 60–90 Hz.
  - **Laser movement:** passed to the page at most ~30 times a second, and no longer starts copies by itself. Hover changes are reported by the page when the laser enters or leaves an element.
  - **Copy windows:** shortened to 0.2 s after a click and 0.15 s after a reported change.
  - **Copied pixels:** only the visible panel columns and the Control Bar band, not the full page width.
  - **Texture format:** B8G8R8A8 with SteamVR's premultiplied-alpha flag, which removes the per-pixel format conversion. Raw uploads still convert.

  **Open:** a headset receipt of scrolling, hovering and idle with the panel open versus closed, plus a check that colors and edges look unchanged.
- **P0 headset receipt and benchmark (same evening).** A recorded headset session, as system CPU across 8 cores and FrameWork's three processes as a share of one core:

  | Phase | System CPU | FrameWork | GPU |
  |---|---|---|---|
  | Panel closed | 14–15% | ~1% | ~32% |
  | Panel open, laser off | 14–16% | ~3% | ~32% |
  | Laser resting on the panel | 15–16% | ~7% | ~32% |
  | Scrolling Diagnostics | 19–21% | ~35% | ~32% |
  | Switching modules | 21–30% | 30–45% | ~33% |

  - **GPU:** the ~32% is SteamVR's compositor with the panel open or closed; FrameWork's own GPU time is 0.1–0.2%.
  - **Where scrolling costs:** profiles show Qt Quick software-blending every Chromium frame into its buffer and Chromium's software compositor. Both scale with page area and frame rate. Our frame copy adds only 2–5% of a core.
  - **Offscreen benchmark** (the real page with captured data, scrolled at 20 Hz):
    - Page width: 35% of a core at 1800 px (the Control Bar across the window) versus 22% at 614 px (panel only).
    - Composited scrolling saves 10 points (45% without it).
    - An opaque page and fewer raster threads do not help.
    - GPU rendering in the offscreen setup either crashes or renders nothing; it would need a real display connection.

  **Levers, in order:**
  1. **Done (deployed Nov 12, awaiting headset receipt):** unchanged Control Bar buttons and rail tabs stay in place across renders and the bar's 5 s refresh; only what changed is redrawn.
  2. **Done (deployed Nov 12, awaiting headset receipt):** a Control Bar docked across the window is drawn by its own page (`native/bar.html`), as wide as the window and as tall as the bar. The panel page stays panel-sized and keeps the bar hidden, with its state and actions. The bar page shows a copy and passes taps and slider moves back. Both pages share one renderer process. The bar page is checked locally in Qt WebEngine (rendering, size reports, forwarded taps and sliders). First headset pass (Nov 12): the panel looked right; scrolling measured about 28% of a core (helper ~20, renderer ~8) and module switching about 25% (was 30–45%). It found two problems, both fixed and redeployed, awaiting a second pass: the bar page's volume slider stopped after 1% (the row was replaced under the held handle; the bar page now updates elements in place), and resizing the panel or bar was slow and jumpy (see the release notes: each step re-laid out the page, with renderer 70–96% and helper up to 69% of a core). Second pass: the slider works and resizing is smooth, but resizing grew surfaces both ways (a stretched picture keeps its proportions). Third pass: waiting for a pause before reflowing cut into the panel when shrinking and left a blank extension when growing. Resizing now reflows continuously, one layout at a time, with the canvas only bridging each layout. A bar docked above the window is capped at the window's width. Fourth pass: surfaces left the window's curve while resized. A docked bar now stays on it during the drag, grows per its dock, and curved surfaces resize along their arc (checked numerically). **Open:** headset check of a docked bar and a docked panel being resized; if a docked panel still leaves the curve, record exactly when.
  3. Optionally lower the interaction frame rate.
  4. Research a GPU-rendered path.
- **P0: Slow interactions. Same root cause; the fix needs headset confirmation.** After a click, the new page waited for the next 50 ms copy, then a SHA-1 pass, then upload. The page's change report now triggers an immediate copy, and the copy itself is a fraction of the cost. Background replies no longer rebuild the page twice when a module opens. **Open:** confirm that module switching, dropdowns and expanding/collapsing feel immediate.
- **P1: Boot Splash preview. Done.** The preview now opens inline below the Logo/Background pickers and buttons, as wide as the section and square. The eye button toggles it. A failed image says so instead of disappearing. **Open:** check at each Text Size and in the PC embed.

The [Frame Controls parity](FRAME_CONTROLS_PARITY_2026-11-12.md) items were addressed in the same pass. See that document's implementation status. Further feature work waits for the open performance receipts above.

1. **Accept native panel and Control Bar changes.** Reproduce the older invisible/flashing/overlap case, resolve or explain the boot graphics warnings, and exercise docking, detached-bar return/resize, window tilt, taskbar-only streaming, collapsed rail, keyboard and input over games. Record headset observations separately from scripted tests.
2. **Bring privileged Cooling installation into sync.** The newer conflict-fallback code is in the source release but is not installed in `/var/lib/framework-cooling`. Use the existing root installer with stock recovery available, then collect ownership, restore and fault-test receipts. This documentation review did not install it or change the selected profile.
3. **Validate new control and appearance flows.** Audio/microphone, notification view/dismiss/read state, streaming start/stop, native tool hiding/restoration, passthrough and Chaperone effects need observed device checks.
4. **Finish recovery and companion acceptance.** Verify backup formats, malformed/partial restores, PC restart and rollback of replaced PC settings; test quiet networking, Dashboard interactions, content-root migration and independent updates. The [Frame Controls parity review](FRAME_CONTROLS_PARITY_2026-11-12.md) gaps are implemented (November 12); the bidirectional headset/PC checks listed there remain. Keep the Frame interface authoritative.
5. **Record release evidence.** Run the [hardware checklist](../ACCEPTANCE_TESTS.md), boot/video/splash and disabled/enabled resource comparisons. Decide release readiness from these receipts, then reconcile versions, tags and release documentation. Passing local tests is not hardware sign-off.

## Accepted additions from the dossier

### 1. Controller laser research: first visual customization investigation

**Closed, not proceeding (D-028, November 15).** Kept below for the record.

**Former priority:** high research. Determine which SteamVR component owns the system beam on the installed build, and whether a supported or safely reversible color control exists. Color comes first; thickness, glow and other effects follow only if the same route supports them. Test standalone and streamed PCVR separately. Games may draw their own rays.

Valve's [controller-relative overlay transform](https://github.com/ValveSoftware/openvr/wiki/IVROverlay::SetOverlayTransformTrackedDeviceRelative) moves an **application-owned overlay** with a tracked device. It does not establish control over Valve's laser. The [OpenVR laser-hiding issue](https://github.com/ValveSoftware/openvr/issues/1236) is a feature request, not proof of a released API. The proof gate is one correctly aligned, interactive beam with no duplicate native beam, negligible measured frame cost, and clean removal. If the native beam cannot be recolored or cleanly replaced, report that result and keep the setting out of the shipping UI.

### 2. Wrist-mounted FrameWork (next feature after performance, D-025)

**Priority:** the next feature once the performance pass is accepted. The user's design (November 12):

- **At rest:** a themed FrameWork button mounted on the controller (wrist), usable without opening the Steam dashboard.
- **Pressed:** it expands into the navigation rail and the Control Bar, stacked together.
- **A module is chosen:** the Control Bar slides up and the module opens between them.
- **Pressed again:** everything retracts and slides back into the button.
- **Motion:** animated and smooth throughout.
- **Settings:** button position on the controller, viewing angle, size and hand; theme from Theme Studio, like the panel.
- **Hand (user answer):** switchable between left and right.
- **Visibility (user answer):** the button shows only while its face is turned toward the wearer. The viewable angle is a user setting: the button appears when the angle between its face and the direction to the head is within it. The helper can check this each frame from the controller and head poses at negligible cost.
- **Dashboard panel (user answer):** keeps working as it does today, alongside the wrist version.

**Technical route, to prove in a spike first:**
- An application-owned overlay attached to the controller with [`SetOverlayTransformTrackedDeviceRelative`](https://github.com/ValveSoftware/openvr/wiki/IVROverlay::SetOverlayTransformTrackedDeviceRelative), outside the dashboard. The helper already marks the detached bar `MakeOverlaysInteractiveIfVisible`; whether the Frame's runtime gives a laser to a non-dashboard overlay this way is unverified.
- Reuse the panel page, Control Bar, rail and modules (and the separate bar page from the performance pass). Do not build a second UI.
- **Performance constraint:** the pages render in software, so the motion should come from moving and cropping the surfaces natively (transforms and texture bounds animated by the helper), not from CSS animations that repaint the page every frame. The folded button is a static texture costing nothing at rest.

**Gates:** one laser and no lost game input while it is shown; measured cost folded, open and hidden; works with the dashboard closed and open; standalone and PCVR; the dashboard panel unaffected. Gaze, dwell and notifications come after the baseline.

### 3. Desktop companion and secure bridge

**Priority:** active product direction. The first Linux desktop GUI, tray, Frame palette sync and SSH-backed Frame controls are implemented. Preserve the working Steam/SteamVR restart path and keep PC versus Frame actions clearly labeled. The SSH channel is encrypted and uses a user-only socket on the Frame; the older Frame-to-PC HTTP bearer channel still needs an encrypted replacement before private logs, clipboard or general file content use it. Keep headset-only controls usable without the PC.

Status and manual repair, explicit two-way text clipboard, basic two-way file transfer with configured folders and size limits, log retrieval and settings backups are implemented. File collisions already receive a generated suffix; user collision choices, checksums, byte progress, cancellation/resume and richer host-side log analysis remain. Optional automatic repair requires a repeatably detected failure, user opt-in, cooldown, bounded retries, post-check and clear history. Background clipboard sync is not implemented. Transfer should back off during poor PCVR link quality. [Frame Control](https://github.com/saphid/frame-control) is a comparison/reference, not implementation evidence for FrameWork.

### 4. Optional incident capture inside Connection Health

**Priority:** active, after measurement of the current passive collector. Add an explicit Diagnostics toggle for bounded event-triggered capture; do not create a second top-level diagnostics module. Start from existing sourced Wi-Fi, stream and PC events. Define a versioned event record with source, wall and monotonic time, severity, session ID, counters and evidence location. Keep capture rate, disk size and retention bounded, with review, redaction, export and deletion. Any pre-event history requires a small optional ring buffer; it cannot be obtained with zero prior sampling. Host upload is opt-in and must use the secure bridge and congestion-aware backoff.

### 5. Standalone performance, then overdrive feasibility

**Priority:** measure stock behavior first. Establish repeatable standalone game scenarios, motion-comfort-relevant P95/P99 frame time, delivered FPS, reprojection, resolution, clocks, power, temperature and heat-soak baselines. Inspect the actual Frame build's exposed CPU/GPU governors, frequency tables and stock controls read-only. Only supported stock-limit settings with measured benefit and clean restore may become profiles. Keep PCVR and standalone results separate.

Runtime frequencies above stock are **research only**. The Linux [OPP library](https://www.kernel.org/doc/html/latest/power/opp.html) documents dynamic entries, but does not show that the Frame GPU driver, regulator or firmware will honor a higher point. Write a device-specific feasibility report before any prototype. Kernel, device-tree, firmware, persistent boot changes, disabled vendor safeguards and guessed voltages remain out of scope. Any later experimental prototype requires a separate explicit scope decision, off-head supervision, reliable telemetry, independent reset, session expiry and a go/no-go gate; a watchdog cannot guarantee recovery from hardware or kernel failure.

### 6. Devices and existing customization

The dossier's proposed Bluetooth Devices hub is **already represented** by the Devices tab; improve its headset acceptance and error states rather than create another hub. Theme Studio remains the shared styling source for the proposed wrist UI. Startup video/splash work stays in Customization. The dossier's separate `framework.status` and `framework.quick` names are logical components within Diagnostics/Control Strip until a split demonstrably improves isolation or navigation.

### 7. Feature updates: gestures and Frame integration (Phase 5, D-028)

**Priority:** after Phases 0–4 and ahead of overclocking. Each item starts with an exploration of options and an implementation route, discussed with the user before building. They fold features seen in other applications into FrameWork, in its own UI:

1. **Knock for passthrough:** knocking on the headset turns passthrough on (and off).
2. **Aux shortcut button remapping:** remap actions onto the Frame's buttons.
3. **Screenshot sync:** Frame screenshots copied to the Steam PC automatically.
4. **Custom multi-monitor display while PC streaming:** M0, monitor visibility and controller Arrange user-confirmed. The user reports the lock/resize, Dashboard transition and NVIDIA compositor crashes resolved after helper revision 8 and the exact-build descriptor-pool workaround. Revision 9 adds the standalone **Monitors** module in the Panel and Bracer, dynamically created virtual outputs (eight active physical/virtual displays total), curvature, portal-authorized controller clicks/dragging and joystick scrolling, and session-bound PC-to-Frame mapping for Panel/Command Bar docking. Both helpers build; Python, native fake-runtime/portal and UI checks pass. New input/docking behavior, lifecycle under full load and performance still need headset acceptance. Named layouts, virtual removal/resolution presets and DMA-BUF remain open. [Interaction update](MULTI_MONITOR_INTERACTION.md), [docking contract](MULTI_MONITOR_DOCKING.md), [compositor root cause](MULTI_MONITOR_DESCRIPTOR_CRASH_2026-11-17.md).

## Delivery order and gates

| Phase | Deliverable | Gate before the next commitment |
|---|---|---|
| 0 | **Complete v1.0.22 stabilization:** performance receipts, native panel/bar acceptance, root Cooling update, new controls, backups (including the PC restore saving what it replaces), cold boot/video/splash, update/recovery checks; then release v1.0.22. | Observed headset results and disabled/enabled first-open, idle resource, frame-time and battery receipts; privileged files verified separately from the user service. |
| 1 | **Finish the wrist menu (D-025–D-027):** measured cost folded and open, dashboard open and closed, standalone and PCVR, text entry on the wrist panel. Laser colour research is dropped (D-028). | No gameplay/input regression (met by laser on demand); measured cost; smooth native motion. |
| 2 | **PC companion and secure bridge:** replace the plain-HTTP Frame-to-PC transport; transfer checksums, byte progress, cancel/resume, collision choices and partial-file handling; pairing, revocation and reconnect; backoff on a poor link. Preserve manual Steam/SteamVR recovery. | Pairing/revocation/reconnect, update/restore rollback, transfer integrity and host-versus-headset boundaries. Automatic repair needs a reliable failure detector and post-check. |
| 3 | **Optional bounded incident capture** in Diagnostics, reviewed/redacted export and a PC/headset timeline, extending passive history and the logs ZIP. | Current collector measured first; user controls, bounded storage/retention, provenance, review/deletion and degraded-link backoff. |
| 4 | **Standalone performance profiles:** stock baselines, then stock-limit profiles and benchmark comparison. | Sustained frame-time benefit and full restore under thermal and fault tests. |
| 5 | **Feature updates (section 7):** knock passthrough, button remapping, screenshot sync, multi-monitor streaming. | Per item: an agreed route, no input or performance regression, clean removal. |
| 6 | **Overclocking review:** investigate and evaluate a safe path forward; written feasibility report. Any prototype only after a separate decision. | Driver/firmware path and safety instrumentation proven on this Frame; otherwise close as unsupported. |

Core work runs alongside these steps: retire hardcoded release-target assumptions, add bounded source-aware telemetry and action contracts as actual consumers appear, implement and test module fault isolation, and improve compatibility fingerprints, safe mode, rollback and schema migrations. Existing validation, atomic writes, legacy layout upgrades and installer rollback cover only parts of the original platform plan. The shared FrameWork navigation rail exists; a dedicated native Steam left-menu adapter remains unimplemented and deferred pending a reliable integration route. Do not claim a third-party SDK or marketplace until untrusted-code isolation and permission enforcement exist.

## Parked scope

Workspace snapshots, advanced audio/presence profiles, general media management, broader environment customization and a module marketplace remain unscheduled. Basic speaker/microphone controls and passthrough/Chaperone appearance settings are already implemented and are no longer parked ideas. MP4 conversion remains future work. True immersive startup playback is an exploratory question, separate from Steam's 2D startup movie and SteamOS splash override.

## Decision record

- **D-016:** The November 9 dossier supersedes v0.4's blanket desktop-companion deferral. A unified companion GUI and narrow secure bridge are accepted; the existing token-paired repair service is only a foundation.
- **D-017:** Pointer color is the first laser research target; an app-owned overlay is not a proven system laser replacement.
- **D-018:** Wrist Quick Controls extends the current Control Strip and native overlay, with manual interaction first and gaze/gesture after device validation.
- **D-019:** Optional incident capture belongs in Connection Health/Diagnostics; capture and host transfer require bounded overhead and explicit user controls.
- **D-020:** Stock-limit performance measurement precedes any over-limit research. Overclocking is not an approved shipping feature.
- **D-021:** The Devices hub is implemented in the current code; remaining work is acceptance and refinement.
- **D-022 (November 12 review):** v1.0.22 is deployed development code, not a hardware-accepted release. Native rendering is the preferred installed path again; warm-helper cost and the panel/bar regressions require new receipts. Keep privileged Cooling deployment status separate from matching user-service files.
- **D-023 (November 12 review):** Clipboard, basic files, logs, settings backups, basic audio, Steam notifications and passthrough/Chaperone controls are implemented. Schedule their remaining validation and hardening explicitly; do not describe them as unstarted products or complete the broader incident-capture, secure-transport or advanced-audio plans by implication.
- **D-025 (November 12, user direction):** After the performance pass, the next feature is a wrist-mounted FrameWork. A themed button on the controller expands to the rail and Control Bar, opens modules between them, and retracts into the button. It is usable without the Steam dashboard, animated, and adjustable (position, angle, size). It goes on either hand (switchable) and shows only while its face is turned toward the wearer, within a user-set viewing angle. The dashboard panel keeps working as it does today.
- **D-026 (November 13, user direction):** The wrist button is pressed by touching it with the other controller's tip, not with the laser, so it never takes a running game's input; a touch counts only while the button is showing (its face toward the wearer within the viewing angle) and only after the other controller has been away from it since it appeared. It starts on the left hand. Spike 1 (in the helper): the button, its visibility, touch press opening and closing FrameWork, and Settings for on/off, hand, size, viewing angle, touch distance, and position and rotation on the controller's X/Y/Z axes (user request after the first headset test, where the button could not be rotated or moved sideways and a tap only lit it). The fold-out rail and Control Bar follow once the spike is accepted on the headset.
- **D-027 (November 13, user direction):** Spike 1 accepted (touch press works; the user placed the button on the inner wrist). The wrist button now extends a subset of FrameWork as buttons down the arm (default Apps, Cooling, Diagnostics, Settings; which modules and their order are settings). A chosen module, Settings included, opens in a panel that extends upward from the arm and retracts into it when closed (a first build opened Settings in a floating window; after trying it the user moved Settings onto the arm panel). The buttons are pressed by touch with the other controller's tip. The panel is used by touch (tap, move to scroll, hold to drag), SteamVR's laser, or both, as the user chooses (Panel Input; touch alone was hard on dense pages such as Settings). The wrist button and arm buttons play the panel's own tap sounds. The rail's route follows the arm whatever way the button is turned (the controller's backward axis laid onto the button's face), with a user Rail Direction turn on top; the panel stands upright for reading on the side of the arm that is up when it opens. Settings: arm button size, spacing and direction; panel size, text size, position, rotation and input; animation speed or off. Motion is native (surface transforms and texture bounds), and the module panel is a second, lazily made copy of the panel page that is released after 5 unused minutes. Text entry on the wrist panel is not available yet. Follow-up (same day, user direction): a Wrist Side setting (Inner Wrist / Watch) with each side's placement remembered for switching back, a Reset Wrist Menu action, and the panel's up side chosen from the head's up rather than the room's (switching sides by hand-tuning six angles was too hard). Second follow-up (user direction): laser/touch/both for the wrist and arm buttons (Button Input, touch default), and a lock with direct manipulation when unlocked: the button (with rail and panel), the rail's direction, and the panel (by a handle under it) are picked up with the other controller (touch hold, or laser press) and carried rigidly; the result is written back into the existing placement settings. GPU load with the panel open is being measured before any change. Third follow-up (user direction): discoverability while unlocked (dashed rings, an on-arm hint card, a one-touch Lock button), the panel's move handle as a tab on its top edge, per-side Default Locations, and Settings regrouped into collapsible categories with the wrist position steppers removed; sizes use the standard S/M/L frames and on/off settings standard switches.
- **D-029 (November 15, user direction):** FrameWork's own Controls takes over the aux button actions of Frame Aux Shortcuts and knock passthrough from KnockThru; both apps are retired once it is verified in the headset. All their optional extras stay (VRChat OSC mute, frameeyeosc actions, custom commands, media keys), starting from the user's current mappings. Next after acceptance: screenshot sync, then multi-monitor with virtual monitors.
- **D-030 (November 16, user direction):** Controls keeps no actions that drive other people's apps: the Frame Perf Overlay and frameeyeosc actions are removed (a saved Frame Perf Overlay press becomes SteamVR's performance graph), and what those apps did is to be built into FrameWork itself. The in-panel Bring back for the replaced apps is removed. The three parts are named FrameWork Panel, FrameWork Bracer (was the wrist menu) and FrameWork Command Bar (was the Control Bar). The PC app's Frame Controls gains a Bracer view. The Panel and Command Bar hide while any of the streaming PC's tabs (Desktop, Library, Settings) is selected, since docking does not attach properly to them. Multi-monitor follows the design in [MULTI_MONITOR_DESIGN.md](../MULTI_MONITOR_DESIGN.md).
- **D-028 (November 15, user direction):** Phase 0 stabilization, the open Phase 1 wrist items, Phase 2 PC companion work, Phase 3 incident capture and Phase 4 performance profiles are all to be implemented. Controller laser colour research is not proceeding. New Phase 5, feature updates (knock-to-passthrough, Frame button remapping, screenshot sync to the PC, multi-monitor display while PC streaming), goes ahead of the overclocking work, which becomes Phase 6: an investigation and evaluation of a safe path forward.
- **D-024 (November 12, user direction):** Performance and responsiveness come before further feature work. About 25% CPU/GPU at idle with the panel open, and slow module switching, dropdowns and collapse are P0. Parity and new features wait for measured improvement.
