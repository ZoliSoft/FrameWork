# FrameWork master roadmap v0.5

**Updated:** 2026-11-10 (Pacific)
**Source:** `FrameWork_Concepts_and_Research_Dossier_2026-11-09.docx`, the current repository, and the November 9 Frame deployment/boot observations.
**Supersedes:** [v0.4](FrameWork_Master_Roadmap_v0.4.md). Its `0.x` release targets and pre-install assumptions are historical. The v1.0.18 source includes the Frame customization modules, the Linux PC companion, and a configurable Desktop Dashboard.

## How to read this roadmap

**Implemented** means code exists and has relevant local tests. **Device checked** means a specific behavior has been exercised on the Frame. **Acceptance pending** means the end-to-end headset, cold-boot, update, or performance gate is still open. **Research** is a question, not a promised capability. Individual features can have different statuses within one area.

FrameWork remains an unprivileged headset service with a native OpenVR panel, runtime Steam UI integration, built-in modules, and an optional PC companion. The built-in manifest allowlist and validated RPCs are real; the general worker supervisor, third-party permission sandbox, typed event bus, and module marketplace described in v0.4 are **not implemented**. The roadmap must not imply that manifest permission labels isolate code running under the same Unix user.

**Immediate release gate (November 10):** the v1.0.17 native panel has been reported invisible at rest, flashing on pointer contact, and overlapping the dashboard when it moves. The Steam dashboard fallback is readable, but cannot provide native docking. A detached-placement test and a persistent Vulkan descriptor change need headset confirmation before native docking can be considered restored. The controller-attached interface follows stabilization of this panel and the existing feature set.

## Current application baseline

| Area | Current evidence | Open acceptance or gap |
|---|---|---|
| Core and navigation | `framework/server.py`, `framework/modules.py`, `framework/config.py`, `framework/overlay.py`: user service, seven allowlisted built-in modules, atomic layout, native panel and Steam dashboard fallback. The native helper now starts on first open and stops after 90 seconds closed. | Test cold first-open latency, suspend/resume, Steam update compatibility, controller focus, crash recovery, and disabled-baseline CPU/memory/frame time. Worker isolation, capability broker, migrations and module SDK remain future work. |
| Dock and folders | `modules/dock_folders/`: multiple folders, saved program shortcuts, native actions, optional running-icon consolidation and restore. The shared Apps view has aligned controls, dividers, and persisted Small/Medium/Large icon density. | Repeat headset tests for all target apps, controller input, close/focus behavior, Steam updates and zero-loss unpatch. |
| Cooling and compatibility | `framework/cooling.py`, `framework/conflicts.py`, `framework/fan_probe.py`, `tools/cooling_controller.py`: stock monitoring, profile editor, active Framey/Frame Fan and fan-override checks, optional root-owned controller and stock fallback. The user-level service blocks custom profiles when ownership is uncertain and never writes the fan. The Framey service was absent in the November 10 inventory. | The new root-controller conflict fallback is packaged but needs a sudo-authenticated reinstall on the Frame. Treat live ownership and safety as device state; require stock restore, fault injection, sustained thermal and watchdog receipts before calling active control broadly validated. Unknown apps that write the fan without a service or drop-in remain difficult to detect reliably. |
| Startup and splash | `framework/customization.py`, `framework/steam_movies.py`, `framework/splash.py`: installed/owned/custom WebM catalog, download and preview separate from Set, custom folder/import, readback/rollback, 2048 × 2048 PNG background/logo overrides. | Record repeatable cold-boot playback and audio, shuffle/restore, malformed media, service restart and splash timing. Steam's video fills a 2D startup surface; immersive whole-field video remains research, not an available setting. |
| Themes | `framework/customization.py`, `framework/system_theme.py`, `modules/customization/system_theme.js`: eight built-in themes including Nature, Ocean, Moonlight and HEV; up to 20 custom palettes; opt-in Steam/SteamVR recoloring. | Headset readability, keyboard/focus, high contrast, rollback and new Steam-build compatibility remain release gates. |
| Connection Health and Dashboard | `framework/connection.py`, `framework/diagnostics.py`, `framework/stream_indicator.py`: sourced Wi-Fi/stream/PC observations, nearby-event history limited to 300 events/24 hours, read-only system cards and Control Bar summary. The PC Dashboard has live module summaries in the working tree. | No user-controlled incident capture, export/redaction, cross-device log timeline, shared typed telemetry registry or verified frame-time dashboard yet. Existing proximity is correlation, not root-cause proof. |
| Quick Controls and Devices | `modules/control_strip/`, `framework/radios.py`, `framework/devices.py`: panel-attached quick controls, labeled Control Bar in the shared UI, and a Devices page for Bluetooth plus listed VR hardware. | The controller-attached panel is scheduled after native panel stability and headset acceptance of the existing controls. Capability checks exist for specific actions; a general action registry, overlay input tests and availability gates remain open. |
| PC companion | `pc/framework_pc.py`, `pc/framework_gui.py`, `pc/frame_install.py`, `framework/desktop_rpc.py`, `framework/desktop_utilities.py`: the CachyOS/Linux GUI and tray show PC capture/SteamVR state, retain confirmed Steam and SteamVR restart, and embed the Frame controls in one window. Dashboard, Utilities, and Settings card resize/order/rows persist in the working tree; four-sided moves show a placement shadow. Utilities has manual two-way text clipboard, two-way regular file transfer (up to 2 GB per file, up to 20 at a time), transfer folder inputs directly above each browser pane, and a Frame plus PC log ZIP in `~/Documents/FrameWork/Logs`. PC and Frame roots derive Transfer, Logs, and Boot_Videos; valid Splash Images reside in the root. The active Frame palette syncs over SSH to the UI, header logo, tray, taskbar window icon and launcher icon. A private user-owned socket carries desktop actions inside the Frame; custom boot movies can be previewed locally. First installation fetches the latest numbered GitHub release before SSH preflight and install through the Frame's rollback-capable installer. Each window launch and the Settings action compare the latest GitHub tag with Frame and PC versions independently, then offer the applicable update(s) in a dismissible banner. | Headset acceptance, reboot persistence, deeper file transfer tests, progress/cancel, checksums, collision choices and GUI interaction testing remain. The older Frame-to-PC LAN HTTP bearer channel is still unencrypted; private content uses SSH. Automatic connectivity repair is not implemented. |
| Performance | Passive diagnostics, fan profiles, the lazy native-panel change, and a faster attached-panel movement path exist. The panel now reprojects Steam's measured edge each event frame while dragging and defers full surface scans until motion settles. The November 9 pre-video delay included a pending Steam client update from roughly 16–40 seconds after boot. | Repeat headset drag and dashboard resize tests to verify smoothness and placement; no reproducible disabled/enabled boot or frame-time benchmark, stock clock profile or overclock method. Do not attribute the entire delay or any performance gain without a controlled comparison. |

## Accepted additions from the dossier

### 1. Controller laser research — first visual customization investigation

**Priority:** high research. Determine which SteamVR component owns the system beam on the installed build, and whether a supported or safely reversible color control exists. Color comes first; thickness, glow and other effects follow only if the same route supports them. Test standalone and streamed PCVR separately. Games may draw their own rays.

Valve's [controller-relative overlay transform](https://github.com/ValveSoftware/openvr/wiki/IVROverlay::SetOverlayTransformTrackedDeviceRelative) moves an **application-owned overlay** with a tracked device. It does not establish control over Valve's laser. The [OpenVR laser-hiding issue](https://github.com/ValveSoftware/openvr/issues/1236) is a feature request, not proof of a released API. The proof gate is one correctly aligned, interactive beam with no duplicate native beam, negligible measured frame cost, and clean removal. If the native beam cannot be recolored or cleanly replaced, report that result and keep the setting out of the shipping UI.

### 2. Wrist and head-mounted Quick Controls

**Priority:** after native panel stability and acceptance of the current feature set. Build on the existing native panel and Control Bar. First make a small controller-attached icon and two working actions with manual show/hide, adjustable left/right transform, and a reliable way to restore the current panel. Test movement, clicking, game input coexistence, standalone and PCVR. Then add an expandable forearm layout, saved size/orientation and optional head/view placement. Wrist orientation reveal, gaze, dwell and notifications come after the baseline is usable; eye-gaze availability for an independent overlay is unverified. Reuse existing action providers rather than implementing a second radio or fan controller.

### 3. Desktop companion and secure bridge

**Priority:** active product direction. The first Linux desktop GUI, tray, Frame palette sync and SSH-backed Frame controls are implemented. Preserve the working Steam/SteamVR restart path and keep PC versus Frame actions clearly labeled. The SSH channel is encrypted and uses a user-only socket on the Frame; the older Frame-to-PC HTTP bearer channel still needs an encrypted replacement before private logs, clipboard or general file content use it. Keep headset-only controls usable without the PC.

Status and manual repair, explicit two-way text clipboard, basic two-way file transfer with configured folders and size limits, and log retrieval are implemented. Next: checksums, progress and cancellation, richer host-side log analysis, and optional automatic repair only for a repeatably detected failure, with user opt-in, cooldown, bounded retries, post-check and clear history. Background clipboard sync remains off unless separately designed and enabled. Transfer should back off during poor PCVR link quality. [Frame Control](https://github.com/saphid/frame-control) is a comparison/reference, not implementation evidence for FrameWork.

### 4. Optional incident capture inside Connection Health

**Priority:** active, after measurement of the current passive collector. Add an explicit Diagnostics toggle for bounded event-triggered capture; do not create a second top-level diagnostics module. Start from existing sourced Wi-Fi, stream and PC events. Define a versioned event record with source, wall and monotonic time, severity, session ID, counters and evidence location. Keep capture rate, disk size and retention bounded, with review, redaction, export and deletion. Any pre-event history requires a small optional ring buffer; it cannot be obtained with zero prior sampling. Host upload is opt-in and must use the secure bridge and congestion-aware backoff.

### 5. Standalone performance, then overdrive feasibility

**Priority:** measure stock behavior first. Establish repeatable standalone game scenarios, motion-comfort-relevant P95/P99 frame time, delivered FPS, reprojection, resolution, clocks, power, temperature and heat-soak baselines. Inspect the actual Frame build's exposed CPU/GPU governors, frequency tables and stock controls read-only. Only supported stock-limit settings with measured benefit and clean restore may become profiles. Keep PCVR and standalone results separate.

Runtime frequencies above stock are **research only**. The Linux [OPP library](https://www.kernel.org/doc/html/latest/power/opp.html) documents dynamic entries, but does not show that the Frame GPU driver, regulator or firmware will honor a higher point. Write a device-specific feasibility report before any prototype. Kernel, device-tree, firmware, persistent boot changes, disabled vendor safeguards and guessed voltages remain out of scope. Any later experimental prototype requires a separate explicit scope decision, off-head supervision, reliable telemetry, independent reset, session expiry and a go/no-go gate; a watchdog cannot guarantee recovery from hardware or kernel failure.

### 6. Devices and existing customization

The dossier's proposed Bluetooth Devices hub is **already represented** by the Devices tab; improve its headset acceptance and error states rather than create another hub. Theme Studio remains the shared styling source for the proposed wrist UI. Startup video/splash work stays in Customization. The dossier's separate `framework.status` and `framework.quick` names are logical components within Diagnostics/Control Strip until a split demonstrably improves isolation or navigation.

## Delivery order and gates

| Order | Deliverable | Gate before the next commitment |
|---|---|---|
| 0 | Stabilize the current build and publish honest receipts: cold boot/video/splash, first-open latency, idle memory, frame-time and battery comparison, headset input, Steam update recovery. | Baselines and regression results include FrameWork disabled and enabled; no unsupported success claims. |
| 1 | Read-only native-laser ownership investigation and controller-relative overlay spike; small wrist Quick Controls prototype. | Exactly one beam if pointer replacement is pursued; no gameplay/input regression; measured overlay cost. Pointer research may end with a documented blocker. |
| 2 | Harden the installed PC GUI and SSH control bridge; preserve confirmed Steam/SteamVR restart, add measured recovery checks, and replace the remaining plain-HTTP Frame-to-PC channel. | Verify pairing, revocation, reconnect, rollback, media transfer edge cases and host-versus-headset action boundaries. Automatic repair follows only after the known-failure detector and post-check are reliable. |
| 3 | Two-way clipboard and files, then optional diagnostic bundles and PC/headset timeline. | No silent clipboard change, no path escape, bounded transfer/capture, redaction review, degraded-link backoff. |
| 4 | Stock-limit standalone performance profiles and benchmark comparison. | Sustained frame-time benefit and full restore under thermal/fault tests. |
| 5 | Written overdrive feasibility review; conditional prototype only after a separate decision. | Driver/firmware path and safety instrumentation proven on this Frame; otherwise close as unsupported. |

Core work runs alongside these steps: retire hardcoded release-target assumptions, add bounded source-aware telemetry and action contracts as actual consumers appear, test module fault isolation, and improve compatibility/rollback. Do not claim a third-party SDK or marketplace until untrusted-code isolation and permission enforcement exist.

## Parked scope

Workspace snapshots, advanced audio/presence profiles, media management, environment customization and a module marketplace remain unscheduled. Basic audio controls may be considered as verified Quick Controls actions. True immersive startup playback is an exploratory question, separate from Steam's 2D startup movie and SteamOS splash override.

## Decision record

- **D-016:** The November 9 dossier supersedes v0.4's blanket desktop-companion deferral. A unified companion GUI and narrow secure bridge are accepted; the existing token-paired repair service is only a foundation.
- **D-017:** Pointer color is the first laser research target; an app-owned overlay is not a proven system laser replacement.
- **D-018:** Wrist Quick Controls extends the current Control Strip and native overlay, with manual interaction first and gaze/gesture after device validation.
- **D-019:** Optional incident capture belongs in Connection Health/Diagnostics; capture and host transfer require bounded overhead and explicit user controls.
- **D-020:** Stock-limit performance measurement precedes any over-limit research. Overclocking is not an approved shipping feature.
- **D-021:** The Devices hub is implemented in the current code; remaining work is acceptance and refinement.
