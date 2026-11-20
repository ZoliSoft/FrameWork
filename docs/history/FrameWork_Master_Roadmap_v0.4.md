# FrameWork — Modular Steam Frame Customization Platform

> Historical plan. [Roadmap v0.5](../FrameWork_Master_Roadmap_v0.5.md) records the current application state and November 9 dossier decisions. The release targets and pre-install status below are superseded.

**Consolidated master roadmap v0.4 — 2026-11-07 (Pacific)**  
**Target:** Steam Frame / ARM64 SteamOS / SteamVR  
**Maturity:** Research and architecture. No FrameWork installation or live-device proof has been performed.  
**Supersedes:** v0.3 master roadmap; retains the modular platform, Dock/Folders, Fan Control, Startup Studio, Theme Studio and navigation plans. Adds three **confirmed active** modules: unified Connection Health, Quick Controls and System Dashboard. Moves other optional feature ideas out of the active roadmap.

## 1. Vision, goals and non-negotiables

**Mission:** Build an independent, modular Steam Frame customization and management platform that can grow beyond Framey's current functionality. FrameWork itself provides a durable module runtime, UI integration layer, lifecycle manager, permissions, diagnostics and backups; actual features ship as independently controllable modules.

**Product outcomes:** (1) genuinely consolidate multiple running VR dashboard entries into user-managed folders; (2) provide dependable, safe fan monitoring and controls; (3) offer visual themes and interface colors; (4) allow locally available Steam-owned and user-supplied startup movies where technically feasible; (5) explain Wi-Fi, transport and PCVR streaming failures in one correlated diagnostic view; (6) provide quick actions and a trustworthy hardware/status dashboard; (7) grow through independently maintained modules without sacrificing performance or safety.

**Non-negotiables:**

1. **Modular by construction:** FrameWork Core must function even if all optional modules are disabled; each module owns its settings, UI, runtime and removal path.
2. **Seamless in-headset UX:** Native-feeling controller/laser navigation, accessible hit targets, understandable error states; SSH/PC tools only for engineering and exceptional recovery.
3. **Low overhead and offline-first:** No required cloud, web server on LAN, recurring GPU-heavy background work, unnecessary polling, or in-game interruptions.
4. **Do not patch Valve binaries or read-only OS content:** Use user-home installations, reversible in-memory UI hooks, optional least-privileged services, version-aware restoration.
5. **Coexistence first:** Detect Framey, Frame Fan, other patchers and overlapping startup/theme integrations; never silently race for a patch point or fan-control device.
6. **Capability isolation:** UI-only modules have no blanket device/root access; privileged actions mediated by narrowly scoped broker/service with explicit user consent.
7. **Safe failure and recovery:** Unknown Steam UI versions disable affected modules, not the core; startup always proceeds on intro failure; fan-control failure returns to verified safe stock behavior.
8. **Persistent versioned settings:** XDG user directories; atomic writes, backups, migrations, import/export, dry-run and rollback.
9. **Respect entitlements/licensing:** Detect user-owned Steam movies; do not bypass ownership, silently download unauthorized media, or redistribute Valve media.
10. **Evidence-driven releases:** Tests and headset acceptance receipts distinguish documented APIs, community prototypes, our own hardware validation and unproven concepts.
11. **One source of telemetry truth:** System Dashboard subscribes to shared, typed metrics from Fan Control and Connection Health; avoid duplicate sensor polling, conflicting interpretations and inconsistent timestamps.
12. **No assumption of unsupported APIs:** Streaming performance indicators, brightness/passthrough actions and host diagnostics appear only when verified on-device; otherwise mark them unavailable rather than fabricate values.

## 2. Research findings and unresolved interface questions

### Verified by documentation/community reports

- Valve documents Developer Mode for SSH/ADB and the headset's SteamOS environment. Its root filesystem is normally read-only; modifications to it can be overwritten by OS updates.
- The Steam Frame runs SteamVR and gamescope, with a *separate* nested Plasma desktop session. The Steam shell, SteamVR dashboard, and nested desktop are not the same UI or session.
- The Steam CEF `SharedJSContext` is reported on loopback `127.0.0.1:8080`; a SteamVR `vrwebhelper` `systemui` page may expose a separate CDP endpoint at `127.0.0.1:8087` when locally enabled. These are unofficial internal surfaces, not a Valve-stable plugin SDK.
- `steam-frame-nix` provides runtime injection, idempotent patching, unpatching, signature-based matching, and user-home persistence; it also patches the Steam launcher and SteamVR dashboard without changing Valve files.
- Framey has implemented an injected bottom-bar entry and popup plugin panel on a headset; its current hardware verification is not exhaustive across Steam/SteamVR versions.
- Valve's OpenVR `IVROverlay::CreateDashboardOverlay` is a documented mechanism for adding a standalone dashboard panel. It is not equivalent to editing existing icons.
- Valve states that apps opened from Desktop can create their own icons in the VR dashboard. Those are running-panel entries, not persistent launch shortcuts.
- The SteamVR browser profile may be erased at startup: do not store critical layout data only in DOM/sessionStorage/localStorage.
- Existing patches can be laser-only. Gamepad/D-pad focus support must be explicitly evaluated and implemented.

### Not yet proven on the target device

- Which process and target context owns the **specific** bottom dock entries visible with Auxiliary Button Configuration and Knockthrough running, on the user's installed SteamOS/SteamVR builds.
- Whether a running-item native dock entry can be selectively hidden while preserving switching, close, focus and overlay presentation.
- Whether native left-side Steam menu entries can be inserted using a durable route/action rather than brittle DOM-only positioning on this build.
- Whether dragged running entries can be reliably identified and added to folders using VR laser/controller input.
- The interaction of FrameWork with existing Frame Utility Hub and other injected utilities/patches.

**Engineering gate:** These must be answered by read-only reconnaissance and disposable in-memory prototypes before claiming native consolidation.

## 3. UI surface and integration strategy

| Surface | Design | Implementation | Relative risk |
|---|---|---|---|
| Bottom dashboard bar | Multiple folder icons; grouped running entries | Runtime CEF patch to the owning Steam or SteamVR context; native presentation retained when possible | Medium/high; grouping and suppression unproven |
| Folder popup | User-defined folders, running counts, launch/switch/close actions | Injected React/DOM panel anchored to folder button with state from local user service | Medium |
| Native Steam left navigation | Optional FrameWork entry / pinned folders / custom utilities section | Probe Steam client React router, route descriptors and navigation focus integration; patch only if exact signatures match | High; build-dependent |
| Independent side drawer | Folder tree, favorites, profile switcher, settings | An independent UI within an injected CEF page, or an OpenVR dashboard overlay as fallback | Low/medium |
| Standalone overlay | Full manager and recovery UI | OpenVR `CreateDashboardOverlay` / gamescope panel and local UI | Low/medium; different UX |
| Nested Plasma | Config/editor window only; not the VR dock itself | Standard Linux desktop program | Low; does **not** solve the core request alone |

**Recommendation:** Target native-looking bottom dock folders first; retain an independent side drawer as a safe fallback. Treat Steam's left navigation as a distinct adapter. Avoid building the entire product around one DOM selector or one unofficial plugin loader.

## 4. Core platform architecture — `framework.core`

```text
Steam / SteamVR shell (Valve-owned; modified only in memory)
  ├── Steam UI adapter          ─┐
  ├── SteamVR dashboard adapter ├─ UI Slot Registry (dock, sidebar, panel, quick-actions)
  └── OpenVR overlay fallback   ─┘
                       │ local, authenticated IPC
FrameWork Core (user service, per-user state)
  ├── Module Registry + dependency resolver + API version checks
  ├── Module Supervisor: isolated workers, budgets, restart/backoff/quarantine
  ├── Configuration/backup/migration + optional encrypted secret store
  ├── Event Bus + typed command router + permissions/capability broker
  ├── UI slot registration, conflict negotiation, live teardown
  ├── Compatibility fingerprints / update guard / safe mode
  └── Logs, diagnostics, import/export, health and clean uninstall
                       │ permission-filtered operations
  ├── framework.dock         (folders, pinned shortcuts, running panels)
  ├── framework.fan          (read-only sensor monitor + optional protected controller)
  ├── framework.startup      (movie catalog, playback and boot hook)
  ├── framework.theme        (color tokens and scoped CSS patching)
  ├── framework.navigation   (native left rail and fallback sidebar)
  ├── framework.connection   (Wi-Fi + PCVR streaming, one correlated diagnosis)
  ├── framework.quick        (capability-gated quick controls and module actions)
  ├── framework.status       (read-only dashboard; consumes shared telemetry)
  └── community modules      (after SDK and sandbox/review work)
```

**Runtime suggestion:** Python 3 user daemon with small, supervised out-of-process workers and a TypeScript UI compiled to plain JavaScript. Benchmark on the Frame before freezing this stack. Native OpenVR code, FFmpeg, or a privileged broker is installed only by modules that need it. Native binary/module support must be ARM64 aware.

**Local state:**

- `~/.config/framework-steamframe/` — global settings, module manifests, user-selected profiles.
- `~/.local/share/framework-steamframe/modules/<module-id>/` — application-owned code/assets (never copy into Valve's installed bundles).
- `~/.local/state/framework-steamframe/` — logs, acceptance receipts, compatibility signatures, backups, safe-mode status.
- `~/.config/systemd/user/framework-steamframe.service` — main user-level runtime.
- Optional protected fan controller is a *separate*, minimal, explicitly installed service with a distinct rollback/restore contract; never a magic root shell inside plugins.

**Module manifest — proposed contract (illustrative only):**

```json
{
  "id": "framework.startup",
  "version": "0.1.0",
  "api": ">=1.0 <2.0",
  "entrypoints": { "ui": "dist/index.js", "worker": "worker/main.py" },
  "slots": ["framework.sidebar", "framework.settings"],
  "permissions": ["media.read_user_files", "startup.manage_selection"],
  "dependencies": ["framework.core>=0.5"],
  "conflicts": ["external.startup_hook_when_exclusive"]
}
```

**Module lifecycle:** discovery → signature/hash verification → dependency/permission review → stage install → validation → activate → health monitor → suspend/resume → deactivate/rollback → uninstall. Each stage has explicit status and a timeout; upgrades must be atomic and reversible.

**Core event API candidates:** `ui.ready`, `steam.connected`, `steamvr.connected`, `app.opened`, `app.closed`, `overlay.focus_changed`, `system.suspend`, `system.resume`, `profile.changed`, `module.health_changed`, `thermal.warning`, `network.quality_changed`, `network.scan_detected`, `stream.session_changed`, `stream.quality_changed`, `telemetry.sample`, `action.available_changed`. Each event carries typed, versioned data, monotonic and wall-clock timestamps where applicable, provenance and freshness. Modules cannot broadcast forged privileged events. Dispatch must not block the UI thread; high-rate samples should use bounded subscription channels rather than floods of global events.

**Extensibility model:**

- **UI slots**, not arbitrary global DOM access by default: dock button, panel page, left rail entry (if supported), quick action, settings page, notifications.
- **Capabilities**, not blanket process access: e.g. `steam.ui.slot`, `steam.launch`, `system.sensor.read`, `system.fan.control`, `startup.manage_selection`, `files.import_media`, `network.metrics.read`, `stream.metrics.read`, `quick.action.execute`. Read-only visibility never implies permission to change Wi-Fi policy, restart services or control fans.
- **RPC/IPC** over a local Unix socket or similarly local authenticated channel, with peer validation, message limits, permission gates, timeouts and audit records.
- **Isolation**: independent workers supervised by systemd or a core supervisor; a hanging module can be killed and disabled without terminating the core. If untrusted code runs with the same Unix identity, permission labels alone do not make it secure: sandboxing and distribution controls are mandatory before public third-party installs.
- **Shared settings**: modules own their schema; core owns only common feature toggles, profiles, positions and capabilities. Module disable never silently deletes data.

**Transition from Framey:** Phase 0 captures an inventory of Framey, Frame Fan, service overrides, modified controller files and UI patch ownership. FrameWork runs alongside Framey in monitor mode wherever possible. Do not uninstall Framey or remove a privileged override before backing up its actual state and confirming how to restore stock cooling.

## 5. First-class modules and contracts

### 5.1 `framework.dock` — folders and taskbar consolidation (P0)

- Create, rename, reorder, pin and delete multiple folders; different presentation locations (dock, sidebar, quick access).
- Differentiate saved launch shortcuts, currently running windows/panels and OpenVR overlays by stable identity where possible; do not store session-only IDs as persistent identifiers.
- Folder popovers show current running state and preserve launch, focus, switch and close behaviors.
- **Real icon suppression only after an audited live-action mapping succeeds.** If unproven, use supplemental folders and make that limitation visible.
- Two-way editing from in-headset panel; headset reboot and SteamVR restart persistence; keyboard, laser and controller navigation.
- Safety control: `Restore native dock now` that disables only this module's modifications.

**Primary acceptance test:** Auxiliary Button Configuration, Knockthrough and another utility each run; all native entries can be grouped into one folder, all remain reachable/closable, and disabling the module immediately restores stock icons.

### 5.2 `framework.fan` — reliable thermal management (P0, staged)

**Primary requirement:** More predictable behavior than the user's current Framey fan integration, without compromising Valve's protective cooling controls.

- **Stage A (read only):** detect controller ownership, service overrides, fan sysfs path, supported RPM/PWM and sensor sources; monitor temps, command, measured speed, drops, errors, timestamps and service health; collect baseline during idle and workload, suspend and restart.
- **Stage B (control proof):** supervised single-writer controller behind a protected service. Compare stock `deckard-fan-control` behavior with Framey's modified implementation; determine safe authority transfer and restoration, never concurrently issue competing PWM writes.
- **Stage C (profiles):** stock, balanced, quiet, performance, and custom configurable curves *only after* verifying temperature limits, power response, tachometer validity, watchdog/recovery and the actual hardware floor/ceiling.
- Apply a new profile transactionally: validate → stage → activate → confirm real fan response → record result; roll back if confirmation fails. Rate-limit writes; avoid uncontrolled service restart loops.
- Detect sensor dropout, stale readings, fan stall, RPM-command mismatch, controller crash and missing PWM response; recover to verified stock or manufacturer-safe behavior. Define watchdog outside the UI/main module process.
- Provide logs and post-failure receipts suitable for diagnosing the user's reported unreliability. Test reboot, wake, performance load, UI crash, FrameWork crash, SteamVR restart and uninstall.
- Do not assert PWM min/max or absolute safe thermal bounds until confirmed on the actual hardware/firmware.

**Gate before any fan writes:** complete baseline receipt; known-good stock restore; proof of exclusive authority; privileged-service security review; manual opt-in; thermal fail-safe tests.

### 5.3 `framework.startup` — Startup Studio (P1)

**Confirmed reference:** `Blackskydk/steam-frame-intro` demonstrates a headset-relative OpenVR overlay after the compositor starts. Published tests were performed on a particular Frame software build, but its packaged installer was *not* fully clean-boot tested; treat it as an experiment, not a turnkey dependency.

- Discover **locally installed** official Steam startup movies and current Steam selection from supported/discoverable sources. Separately represent **account-owned but not installed**, and *do not claim those can be fetched automatically* until a permitted, documented/verified access method is known.
- UI gallery: thumbnail if available, label/source, duration, local file path status, preview-in-headset, select, shuffle, mute/volume-per-intro, background color/opacity and scaled placement.
- Import locally chosen user videos (MP4/WebM), inspect with `ffprobe`, normalize formats with FFmpeg when available, preserve originals and copy to app-owned storage. Set duration/size limits, cancellation, disk-space checks, and no arbitrary remote URL fetching in the first version.
- Playback phase is **after SteamVR/VR compositor readiness and before the dashboard**, not firmware splash/earliest boot logo. Offer optional dashboard-only intro where available; explicitly test risk of double playback.
- Separate boot-once state from Steam service restart; support preview without reboot; fail-open with bounded timeout if playback fails so normal dashboard always starts.
- Safely snapshot and restore Steam startup selection/shuffle on install/uninstall. Avoid blindly overwriting another project's `steam.service` drop-in or Steam movie selection; detect conflicts and request a user choice.
- v2 ideas: spatial stereoscopic intro, logo compositing, startup conditions, community theme packs, fade-to-dashboard transition; performance and photosensitivity/accessibility checks required.

**Gate:** full cold-boot test with an *installed official movie*, custom clip, mute/shuffle, startup failure injection, restore/uninstall and Steam service restart. Entitlement-related asset discovery remains a separate research ticket.

### 5.4 `framework.theme` — Theme Studio (P1)

**Technology:** compiled, scoped CSS injected through verified Steam/SteamVR UI contexts, plus a shared FrameWork color-token system. Refer to CSSLoader/Millennium conceptually; neither is verified as directly portable to the Frame runtime.

- First release: selectable accent color, background/foreground color tokens, button highlights, folder/icon badges, panel chrome, rounded corners, opacity options and consistent module-native themes.
- Expand to context-specific appearance: Steam library/navigation, VR dashboard, dock, notifications, side drawer, launcher, input fields. A theme declares explicitly which UI surface and which Steam build signatures it supports.
- Realtime preview, Apply/Cancel countdown, one-click stock-theme restore, export/import, multiple named profiles; accessibility presets (large text, high contrast, reduced transparency, reduced motion).
- Runtime CSS namespace and unique patch ownership. Avoid painting safety-critical boundary/guardian indicators or modifying Steam's account/security prompts; prevent unbounded CSS on all domains.
- Advanced: custom font and asset overrides, community theme packs, per-game themes, user-authored color palette editor. Verify font licensing and prohibit unknown code inside simple themes.
- Performance: no expensive animated CSS/blur in the dashboard by default, bounded compositor/GPU impact, suspend effects while in games.

**Gate:** all module panels use the same semantic palette; color previews and rollback work; no broken focus or unreadable text in Steam/SteamVR after reload; Framey still works when FrameWork Theme Studio is disabled.

### 5.5 `framework.navigation` — left rail, quick launch and contextual layouts (P1)

- Native left menu injection only after verified routing/focus integration, with independent FrameWork drawer as the guaranteed fallback.
- One module registry supplies all UI surfaces; no separate folder/launcher databases for dock and sidebar.
- Support gaming, productivity, desktop streaming and troubleshooting profiles, explicitly invoked by the user first; automation later with permissions and careful context detection.

### 5.6 `framework.connection` — Connection Health (P1, target v0.7)

**Scope decision:** Wi-Fi / network Connection Health and PCVR Streaming Monitor are **one module**, not two packages, services or settings pages. They can have internal feature adapters and tabs, but share an event timeline, session identifier, settings, diagnostics and export format.

- **Network view:** show the actual network route/interface used by the stream and, when accessible, the adapter/radio, link status, band/channel, reported signal/quality, BSSID changes, association/disassociation, scanning/roaming events, driver/firmware failure symptoms, reconnects, interface resets and gateway/host reachability.
- **Active diagnostics:** optional rate-limited ping/round-trip-time and loss sampling to the *local gateway* and the configured streaming host; do not confuse ICMP reachability with media-stream transport health, and never require WAN tests. Default diagnostics must be passive or low-overhead; users explicitly start higher-frequency capture.
- **PCVR streaming view:** display per-session connected/disconnected state and whatever Steam/SteamVR telemetry is actually exposed on this build: encode, transport, decode, presentation delay, frame pacing, frames dropped, measured network jitter or application-defined quality metrics. **Never present unavailable fields as measured values.**
- **Correlated diagnostic timeline:** normalize time across headset journal entries, network events and Steam/SteamVR logs; overlay Wi-Fi scans, packet-loss bursts, disconnects, stream quality drops and application/session state. A coincident event is a *correlation*, not proof of causation. Distinguish headset-side, network-path and host-side evidence.
- **Optional host insight:** permit a separate opt-in, independently installable host-side collector later to capture PC encode/render status or host Steam logs when the headset cannot expose them. This is **not** a separate PCVR module and must never be required for headset-only operation. Support CachyOS/Linux host investigation without assuming it is the only host OS.
- **Diagnostic assistance:** show intelligible incident summaries: time, symptoms, nearby events, affected interface, evidence source/confidence and suggested read-only checks. Preserve raw evidence links and bounded context; avoid unsupportable root-cause declarations.
- **Privacy/export:** one-click, user-reviewed ZIP/JSON diagnostics bundle, locally generated and scrubbed for Wi-Fi passwords, external IPs where unnecessary, account names, hostnames, device IDs and session tokens. Let users review what is included before sharing. Short configurable local retention with no automatic upload.
- **Resilience:** session transitions, sleep/resume, time jumps, missing privileged log access and absent Steam telemetry must degrade clearly and gracefully. Do not automatically disable network scans or modify RF/roaming policy.

**Gate:** Reproduce a controlled local network degradation or replay known-quality test logs and demonstrate a coherent incident timeline that accurately distinguishes measured RTT/loss, Wi-Fi events and stream metrics; no fabricated fields, privacy leaks or measurable PCVR performance regression. Verify each exposed metric against its source on the actual device.

### 5.7 `framework.quick` — Quick Controls (P1, target v0.8)

- **Shared action registry:** use Core's typed action descriptors (`id`, title, target, capability, current state, availability, reversible/unsafe classification). This is a user interface for existing module and approved system actions, **not** a second fan/network/system control implementation.
- **User experience:** headset-first quick panel launched from dock, left rail or FrameWork drawer; customizable action order, pinned favorites, toggle/button/slider state, controller/laser focus and clear confirmation/error feedback.
- **Candidate actions:** volume/mute and verified audio selection; open FrameWork modules, folders or diagnostics; switch approved layouts; select fan profiles *only through* `framework.fan`; open system settings; headset brightness, passthrough and wireless toggles only if a supported, safely tested interface exists.
- **Safety:** action capabilities checked in the backend; no shell commands from arbitrary UI plugins. Read-only current state is distinct from executable control. Dangerous/restart/network-affecting operations require explicit confirmation and a recovery path; never provide a one-tap switch that accidentally cuts off an SSH/streaming session.
- **State integrity:** display pending/confirmed/failed, not optimistic success. Timeout, cancellation, duplicate-action suppression and rollback or re-read required where appropriate. Modules must remove unavailable actions from the registry on shutdown.

**Gate:** A selection of independently provided actions from at least three modules can be pinned, invoked, verified and cleanly deregistered; disconnected/unavailable controls are disabled with an explanation. Unsupported hardware settings are not shown as functional.

### 5.8 `framework.status` — System Dashboard (P1, target v0.8)

- **Unified overview:** battery charge and available charging state, CPU/GPU load and temperature if exposed, memory, storage, fan RPM/PWM/controller health and stream/network state, with clear units, labels, timestamps and source descriptions.
- **Shared data plane:** consume typed readings from FrameWork's common telemetry registry and existing Fan/Connection modules. Only create a new sensor collector for metrics not already available; polling and permission ownership remain with the originating component.
- **Contextual views:** concise VR-readable overview with drill-down cards, minimum/maximum and short local trends; network/stream status opens Connection Health, fan status opens Fan Control. Show unavailable/stale sensors distinctly from zero-valued readings.
- **Performance:** event-driven/low-frequency background updates, higher-frequency sampling only while an appropriate view or diagnostic capture is active, bounded histories, memory limits, and no expensive charts or GPU work during games.
- **Privacy and authority:** metrics are read-only; Dashboard cannot write PWM, set Wi-Fi policy or issue privileged commands. Such actions route through Quick Controls and a capability-authorized owning module.

**Gate:** Render available system readings with verified units and source provenance; disconnect a metric provider and confirm stale/unavailable states, no duplicate polling, no error cascade and acceptable battery/CPU/frame-time overhead.

## 6. Feature scope and deferred ideas

### 6.1 Confirmed delivery scope

The following user-facing modules are accepted for the active roadmap (in addition to Core, module lifecycle, UI adapters, compatibility/rollback, and the in-scope navigation/sidebar integration).

| Module | Scope | Priority | Planned delivery target |
|---|---|---|---|
| `framework.dock` | Folders, shortcuts, native running-icon consolidation | P0 | v0.2–0.3 |
| `framework.fan` | Monitor first; reliable exclusive writer and profiles after safety proof | P0 | v0.4 |
| `framework.startup` | Installed Steam movies, imported clips and preview/playback | P1 | v0.5 |
| `framework.theme` | Shared themes, SteamOS/SteamVR appearance and UI colors | P1 | v0.6 |
| **`framework.connection`** | **Unified Wi-Fi/network and PCVR streaming diagnostics with correlation and safe export** | **P1** | **v0.7** |
| **`framework.quick`** | **Capability-checked system/module quick actions** | **P1** | **v0.8** |
| **`framework.status`** | **Read-only hardware, fan, battery, resource and connection dashboard** | **P1** | **v0.8** |
| **`framework.devices`** | Unified "Devices" Tab:** A single location within Framework to manage all paired and discoverable peripherals (controllers, keyboards, mice, etc.) | **P1** |

**Architecture requirement:** `framework.connection` owns all headset-side network and PCVR streaming diagnostics. A separately installable PC host collector may later act as an *adapter feeding that same module*, not as a second competing FrameWork application.

**Core responsibilities, not optional extras:** Module Manager, permissions, fault isolation, updates/compatibility checks, diagnostics, and safe rollback. Left-side navigation / fallback drawer remains part of the existing agreed UI plan; accessibility fundamentals (readable controls, focus, contrast) are baseline quality criteria rather than a separate Accessibility Studio.

### 6.2 Opted out / parked for future review

These additional suggestions are **not scheduled, not in the active backlog, and do not affect v1.0 acceptance** unless later explicitly approved:

- Window Layout/Workspace Manager and automatic per-game scenes.
- Separate advanced Audio Profiles module (basic verified audio actions may appear in Quick Controls).
- Screenshot/recording/media management module.
- Standalone Accessibility Studio (standard accessibility requirements remain mandatory throughout Core/UI).
- Session/playtime/presence and reminder features.
- VR home/environment customization.
- External desktop/mobile management companion app.
- An automatic community Module Gallery / marketplace (the Core remains extensible; developer SDK may still be released after security review).

The optional PC-side *diagnostic collector* for Connection Health is a scoped future adapter, not authorization to develop a general companion app. Keep deferred ideas documented but do not begin implementation or assign dates without a scope decision.

## 7. Integrated phased delivery plan

| Phase / release target | Main deliverable | Parallel work and acceptance gate |
|---|---|---|
| **FW-P0 — Research** | Hardware inventory, Steam/SteamVR UI ownership, Framey/Frame Fan and startup-hook inventory; identify network and streaming telemetry sources | Read-only receipts; no fan writes or persistent UI patches; compatibility and rollback plan |
| **FW-P1 — Core alpha (`0.1.x`)** | User daemon, module manifest loader, UI slots, isolation, settings, diagnostics, shared telemetry/action registries and patch teardown | Run two synthetic modules; crash/hang one and verify the other/core survive; one publishes a metric and another subscribes |
| **FW-P2 — Dock (`0.2.x`)** | Multiple folders, persistent shortcuts, switch/close, stable identities | Three folders survive two restarts; UI disable restores originals |
| **FW-P3 — Consolidation (`0.3.x`)** | Actual running-icon grouping and optional left panel prototype | Three apps → one icon, all functionality preserved; suspend/reload regression tests |
| **FW-P4 — Fan (`0.4.x`)** | Fan monitoring first, safe exclusive control second, verified profiles third | Known-good stock restore and fault-injection acceptance required before writer enablement; research starts in P0 |
| **FW-P5 — Startup (`0.5.x`)** | Steam installed-movie catalog, local media, headset preview, per-boot playback | Full cold-boot test, no double intro, safe uninstall, stock selection restored |
| **FW-P6 — Themes (`0.6.x`)** | Palette editor, themes, CSS patch slots and high-contrast preset | All FrameWork modules inherit shared tokens; live cancel/restore works |
| **FW-P7 — Connection Health (`0.7.x`)** | One integrated network + PCVR streaming module, correlated incident timeline, privacy-reviewed export; navigation/drawer integration | Reproduce network/stream trouble, see accurately sourced timeline with no fabricated metrics; preserve controller/laser UI behavior |
| **FW-P8 — Quick Controls + Dashboard (`0.8.x`)** | Module-driven quick action registry and read-only dashboard subscribing to shared Fan/Connection data | Three-module action test, stale-data handling, no duplicate polling, no unsupported toggles, acceptable performance |
| **FW-P9 — Beta (`0.9.x`)** | SDK, permissions review, installer, update compatibility matrix and community pilot | Community module cannot bypass permissions in tested threat model; rollback verified |
| **FW-P10 — v1.0** | Public stable modular platform with seven accepted modules and dependable navigation | Reproducible install, uninstall, update, safety, diagnostics and battery/frame-time test receipts |

**Delivery policy:** Modules can run in parallel once Core contracts stabilize. The release labels are sequencing targets, not hard promises: a safely read-only Fan Monitor can ship early while privileged fan control remains gated. Connection Health passive read-only collectors and the shared Dashboard metrics registry can be prototyped during Core work without moving their public release forward. Startup Studio research can proceed in parallel. Deferred features are explicitly out of scope.

## 8. Milestone backlog (new and carried forward)

| Ticket | Feature | Priority | Dependency / proof |
|---|---|---|---|
| FW-001 | Baseline OS, Steam/SteamVR, Framey services, version and UI surface inventory | P0 | Device access; read-only |
| FW-002 | Native dock icon registry, focus/close mapping, reversible injection spike | P0 | FW-001 |
| FW-003 | Core module manager, versioned manifest, permission registry | P0 | FW-001 |
| FW-004 | User worker supervisor, health timeouts and process isolation | P0 | FW-003 |
| FW-005 | Compatibility fingerprint, UI patch teardown and safe-mode path | P0 | FW-002/003 |
| FW-006 | Folder settings, persistent identities and in-headset CRUD | P0 | FW-002/003 |
| FW-007 | Multiple folders, shortcut/overlay selection and native input handling | P0 | FW-006 |
| FW-008 | True running-icon consolidation with zero-loss unpatch | P0 | FW-007 |
| FW-009 | Fan controller ownership, Framey override and thermal metrics read-only inventory | P0 | FW-001 |
| FW-010 | Safety plan, stock recovery, exclusive writer and watchdog proof | P0 | FW-009 |
| FW-011 | Fan UI, profile schema, measured-response acceptance | P0/P1 | FW-010 |
| FW-012 | Startup assets & Steam ownership vs installed-file discovery | P1 | FW-001 |
| FW-013 | OpenVR startup playback, preview, bounded boot hook, restoration | P1 | FW-012, Core slots |
| FW-014 | CSS token engine, per-target patch registry and original restoration | P1 | FW-005 |
| FW-015 | Theme Studio palette editor, high-contrast and module-wide tokens | P1 | FW-014 |
| FW-016 | FrameWork left rail and reliable independent drawer fallback | P1 | FW-002/003 |
| FW-017 | Unified Connection Health: Wi-Fi/interface and PCVR session telemetry, one correlated timeline, privacy-scrubbed export | P1 | Observability Core, FW-021 |
| FW-018 | Quick Controls UI: dynamic safe action slots, verified state and controller/laser UX | P1 | FW-022 + UI slots |
| FW-019 | Community SDK, packages, signatures and sandbox threat model | P2/P3 | Core stable |
| FW-020 | Release installer/uninstaller, migration, dependency and conflict resolution | P0 ongoing | Every module |
| FW-021 | Network + SteamVR telemetry source audit: metrics, permissions, timestamps, limitations, optional host adapter feasibility | P0/P1 | FW-001; **read-only** |
| FW-022 | Shared typed telemetry registry and capability-checked action broker | P0/P1 | FW-003/004 |
| FW-023 | System Dashboard: battery, CPU/GPU, temperature, fan, memory, storage, connection, staleness | P1 | FW-022, Fan read-only and Connection sources |
| FW-024 | Connection Health correlation engine, controlled-loss tests and verified export-redaction checks | P1 | FW-017/021 |
| FW-025 | Quick Controls action-confirmation tests, offline/unsupported-state behavior and security audit | P1 | FW-018/022 |
| FW-026 | Dashboard power/CPU/frametime sampling budgets and provider-dropout tests | P1 | FW-023 |

## 9. Acceptance test matrix and baseline metrics

- **System:** clean boot, user login, SteamVR start, sleep/wake, service restart, UI reload, Steam beta update, low disk, corrupted config.
- **Coexistence:** Framey installed/disabled, Frame Fan ownership and overrides, prior startup hooks, overlapping CSS injectors; detection and explicit non-destructive choice.
- **Modules:** install, update, dependency resolution, disable, worker crash, infinite loop, invalid manifest, unauthorized call, rollback, uninstall, import/export.
- **UI:** VR laser, controller focus, keyboard labels, narrow layouts, left rail, dock, panel management, double-click, absent applications and rapid events.
- **Thermal:** baseline stock temperature/power/RPM behavior; safe writer handoff, stale sensor, fan stall/mismatch, app/core/service crash, reboot and overheating fallback.
- **Intro:** official installed movie vs absent owned movie, custom clips (portrait/landscape, with/without audio), cold boot, Steam service restart, shuffle, resume, timeout, uninstall.
- **Theme:** original Steam tokens, high contrast, CSS specificity conflicts, mixed UI contexts, Steam update invalidation, render impact.
- **Connection Health:** dropped Wi-Fi link, scan during streaming, network RTT/loss and stream hitch correlation, SteamVR restart, sleep/resume, empty/denied log access, clocks/timezones, no falsely asserted root cause, redacted opt-in export.
- **Quick Controls:** register/unregister per-module actions, absent hardware support, controller focus, action failure/timeout, permission rejection, confirmation for network-disrupting actions, state verification rather than optimistic success.
- **System Dashboard:** live/stale/unavailable data, correct units/timebases, shared sensor providers, provider crash, no duplicate polling, lightweight hidden-panel behavior and battery/frametime impact.
- **Performance:** headset battery drain, thermal overhead, memory, CPU duty cycle and streamed-frame timing compared with disabled baseline; no unverified numeric claims.

## 10. First technical spike: read-only procedure

**No changes to the device yet.** First inspect the installed environment from a headset terminal or SSH session and record output. Commands below are intended to be fish-compatible and read-only (no systemctl mutations):

```fish
printf '%s\n' '=== OS ==='
cat /etc/os-release
uname -m
printf '%s\n' '=== Steam / SteamVR process names ==='
ps -eo pid,comm,args | rg -i 'steamwebhelper|vrwebhelper|vrdashboard|vrserver|gamescope' | head -n 35
printf '%s\n' '=== Local UI debugger ports ==='
ss -ltn | rg '(:8080|:8087|:8081|:8088)' || true
printf '%s\n' '=== Port-forward service enablement ==='
systemctl is-enabled steam-web-debug-portforward steamvr-web-debug-portforward 2>&1
printf '%s\n' '=== SteamVR service (outer user session) ==='
systemctl --user is-active steamvr.service 2>&1
printf '%s\n' '=== Local CEF target page titles (only if 8080 is responding) ==='
curl -fsS --max-time 2 http://127.0.0.1:8080/json/list | python3 -c 'import json,sys; print("\n".join(str(v.get("title", "")) for v in json.load(sys.stdin)))'
```

If `ss` shows `0.0.0.0:8081` or `0.0.0.0:8088`, stop before any UI injection and address the exposure. Never forward or open the local CDP debugger to the LAN. A developer mode setting may expose LAN-forwarded debugger ports even though UI patches themselves require only local access.

The first *modifying* prototype, separately approved and disposable, should inject one clearly labeled test folder and verify reversible teardown. Only then attempt grouping/removal of any real app icons.

## 11. Baseline risks and mitigations

| Risk | Impact | Policy |
|---|---|---|
| Steam/SteamVR updates rename modules or DOM | Broken buttons or lost icons | Build/version fingerprints; signature uniqueness checks; fail closed and revert |
| Hiding a live icon breaks window focus/close | User cannot switch apps | Never hide before switch/close tests; toggle restore; all actions must be mirrored |
| Different UI processes own dock vs nav | Single adapter insufficient | Separate Steam and SteamVR adapters, unified state backend |
| Gamepad focus excludes injected controls | Poor accessibility | Native React focus integration where possible; test laser AND controller; fallback drawer |
| SteamVR web cache is cleared | Lost config | XDG user-home persistence with atomic updates and backups |
| Remote CEF debugger exposed | Code execution possible for LAN peers | Bind loopback only; audit/disable LAN forwards; never ship exposed debugging |
| UI patch collides with other plugins | Flicker, duplicate controls or broken layout | Unique ownership and namespace, cooperative hooks, detection, priority, unpatch |
| Privileged changes to SteamOS | Updates break device | Unprivileged core; a minimal, auditable protected fan service only when explicitly enabled; no read-only OS patch by default |
| Unknown apps/unstable IDs | Wrong folder membership | Stable ID matching, session-only runtime IDs, ambiguous-match warning |
| Public plugin ecosystem runs arbitrary code | Account/device compromise | Keep third-party plugins out of MVP; explicit permissions and trusted sources later |
| Reusing third-party source inappropriately | Licensing conflicts | Review license for each dependency; reference designs without copying if incompatible |

### Added module-system risks

| Risk | Mitigation |
|---|---|
| Untrusted module executes privileged commands | Independent worker processes; capability broker; no root by default; signed/trusted source policies |
| Two thermal services fight for PWM ownership | Ownership inspection, exclusive single writer, refuse enablement on conflict, verified stock fallback |
| Intro blocks Steam startup | Run at correct startup phase with bounded timeout, fail-open, independent status/rollback |
| Purchased movies absent from local install | Distinguish owned vs installed; show unavailable with explanation rather than pretending playback works |
| CSS selector changes make UI unreadable | Scoped tokens, signature checks, live preview/cancel, `restore stock theme` shortcut |
| Connection Health diagnostics expose private data | Opt-in capture, local retention bounds, user-reviewed redaction before export; no default cloud upload |
| Network and stream timelines misattribute cause | Record source and timestamp for every event; distinguish correlation from causation; label unknown metrics and unavailable host data |
| Quick Controls trigger risky or stale actions | Capability-gated execution, confirm/high-risk operations, actual-state readback, action timeouts and recovery |
| Dashboard sensors race or over-poll | One telemetry provider per source, bounded subscribers, hidden-panel throttling, strict freshness handling |
| Fan/CPU/GPU monitoring drains battery | Event-driven collection, low frequency at idle and suspension while unused |
| Existing Framey installation becomes unusable | Compatible coexistence and explicit migration; no automatic uninstall or override ownership theft |

## 12. Performance and security acceptance targets (proposed, not measured)

- Resident daemon idle CPU approximately negligible; no continuous high-frequency DOM polling (event-driven with bounded fallback checks).
- Small, bounded memory footprint, per-module budgets, no repeated rendering when dashboard isn't in use.
- Frame-time and wireless PC-streaming latency show no statistically meaningful regression versus pre-install baseline; quantify on device. Connection Health baseline collection is passive/low-rate; burst capture is user initiated and bounded.
- Telemetry display includes units, source, timestamp and freshness; monitoring services remain read-only unless their explicitly approved owner provides a protected action.
- Quick Controls does not report success until the owning provider acknowledges the action and confirms final state (where observability permits).
- Every injected feature unpatches completely; failure of one feature doesn't disable the Steam dashboard.
- Debugger endpoints remain local to headset and no service listens on the LAN.
- No user data loss across upgrades, rollback or uninstall; settings export offered.

## 13. Architecture and scope decision log

- D-001: The product is **a modular platform** rather than a single-purpose dock patch or a dependency on Framey.
- D-002: The **Core + independent modules** model, with supervised workers and capability-checked IPC, takes precedence over feature breadth.
- D-003: Multiple folders and *real running-icon consolidation* remain the signature first user-visible result.
- D-004: Fan Control is a first-class high-priority module; begins read-only, with physical device control gated on exclusive ownership and fail-safe tests.
- D-005: Startup Studio is an early opt-in module, with Steam-owned/installed media support investigated before offering unsupported download/sync assumptions.
- D-006: Theme Studio uses shared semantic UI color tokens and in-memory scoped CSS; accessible restore/cancel paths are mandatory.
- D-007: Native left-side navigation is conditional; independent FrameWork sidebar/drawer is the guaranteed fallback.
- D-008: FrameWork cannot require external LAN-exposed Steam debugger ports, an external workstation, or a cloud account for normal operation.
- D-009: Framey coexistence/migration is explicit, reversible and conservative, particularly where modified fan-controller files or systemd overrides are involved.
- D-010: Community ecosystem and automatic module marketplace come after permission/sandbox model and accepted on-device stability.
- **D-011:** User explicitly approved a **single** `framework.connection` module that joins Connection Health and PCVR streaming diagnostics; do not split them into separate release modules.
- **D-012:** `framework.quick` and `framework.status` are now **active, first-class deliverables**, not tentative catalog items.
- **D-013:** Dashboard uses shared telemetry and does not own fan writes or independent network modifications; Quick Controls uses authorized action providers and verified states.
- **D-014:** Standalone workspace, advanced audio, media, accessibility studio, presence, environment, general companion and module marketplace suggestions are **deferred / opted out** pending explicit future approval.
- **D-015:** v0.7 targets Connection Health; v0.8 targets Quick Controls and System Dashboard, subject to hardware source verification and safety gates.

## 14. Research bibliography (reviewed 2026-11-07)

**Valve and primary technical references**

- Steam Frame setup: https://partner.steamgames.com/doc/steamhardware/steamframe/setup
- Steam Frame debugging: https://partner.steamgames.com/doc/steamhardware/steamframe/debugging
- Steam Frame support: https://help.steampowered.com/en/faqs/view/2668-0B6E-79E0-A85B
- OpenVR API: https://github.com/ValveSoftware/openvr
- Steam Points Shop startup movies: https://store.steampowered.com/points/shop/c/startupmovie
- Steamworks startup-movie standards: https://partner.steamgames.com/doc/marketing/pointsshopitems?l=english

**Reference implementations; do not assume drop-in compatibility**

- steam-frame-nix runtime UI patches: https://github.com/lhns/steam-frame-nix
- Framey loader: https://github.com/chaosfox26/framey
- Framey Fan Control: https://github.com/chaosfox26/frame-fan
- Steam Frame Intro (experimental OpenVR player): https://github.com/Blackskydk/steam-frame-intro
- CSSLoader-Desktop (Steam CSS ideas, not validated on Frame): https://github.com/DeckThemes/CSSLoader-Desktop
- Millennium (Steam desktop UI extensions, not validated on Frame): https://github.com/BossSloth/millennium
- Frame Control: https://github.com/saphid/frame-control

**Community feature signal**

- Steam Frame Points Shop/boot customization discussion: https://www.reddit.com/r/SteamFrame/comments/1x42zvg/steam_point_store/
- Startup videos community wish list: https://www.reddit.com/r/SteamFrame/comments/1x6g84y/custom_splash_screens_or_startup_vids/
- Additional community feature ideas: https://www.reddit.com/r/SteamFrame/comments/1ugnz90/possible_point_shop_items/

**Confidence note:** Source projects prove specific technical patterns in their own environments, not that all proposed FrameWork functionality works. Every Steam Frame change is gated by live-device verification and recorded before being marketed as supported.

## 15. Net-New Feature Considerations
**Bluetooth Device Management Hub**
*   **Objective:** Streamline peripheral management by providing a centralized interface for Bluetooth communications, eliminating the need to navigate deep OS-level menus.
*   **Core Functionality:**
    *   **Unified "Devices" Tab:** A single location within Framework to manage all paired and discoverable peripherals (controllers, keyboards, mice, etc.).
    *   **Rapid Pairing/Toggling:** Simplified workflow for initiating new pairings or quickly cycling through active connections.
    *   **Connection Status Display:** Real-time visibility into the status of connected Bluetooth devices to ensure reliable input during VR sessions. Battery level, etc should be visible next to each device.
*   **Strategic Alignment:** This aligns with the "Mission Control" philosophy by reducing friction and providing a plug-and-play experience. It ensures that managing hardware stays out of the way of the primary experience, keeping everything accessible under a single, bespoke umbrella.
