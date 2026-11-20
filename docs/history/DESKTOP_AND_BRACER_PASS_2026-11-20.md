# Desktop app and Bracer pass (2026-11-20)

Follows the [cleanup pass](CLEANUP_PASS_2026-11-20.md) the same day.

## PC app idle CPU: about 19.5% → 0.1–0.3% of a core

Measured on the tray app (`framework_gui.py`, window open, no interaction), per tab, 20 s each,
offscreen with live Frame data:

| Tab | Before | After |
|---|---|---|
| Dashboard | 3.8% | 0.1% |
| Frame Controls → Panel | 3.7% | 0.1% |
| Frame Controls → Bracer | 16.2% | 0.3% |
| Settings | 3.7% | 0.1% |

The installed tray app measured 19.5% over 60 s. Every Frame state reply (every few seconds; more
often on the Bracer view) re-applied the theme, and `setStyleSheet` on the window and the
application repolishes every widget: 5 ms each time, plus about 20,000 Python event-filter
calls it set off. The theme is now applied only when it changes, and the connection dot and
battery reading are only restyled when their colour changes (`set_color`). Tests:
`test_pc_gui` (unchanged theme is not restyled; colours are set only on change).

The companion service (`framework_pc.py`, 0.8%) scanned every process for SteamVR twice a second
(1.2 ms each) to refresh a capacity reading kept for 5 s; it now scans only when the reading is due.

## Dashboard switches

Bluetooth (Devices), Knocks (Controls) and Capture Protection (Tweaks) were "Turn … On/Off"
buttons with an "On/Off" reading beside them. Each is now a switch showing its state; the
duplicate readings are gone (Controls shows the number of calibrated knock types instead).

## Bracer settings

Same in the headset (Settings → Bracers) and the PC (Frame Controls → Bracer).

- **Structure.** "This Bracer" at the top (which Bracer, Show This Bracer, Arm, FrameWork Button,
  Edit Bracer), then three tabs: **Buttons**, **Fit**, **Behavior**. The third level of tabs
  (Fit → Body Fit / Handle / Saved Position; Buttons → Placement / Modules / Quick Actions) and
  the separate Panel tab are gone; Module Panel is a group under Behavior. The legacy settings for
  runtimes older than the octagonal Bracer, and their preview, are removed (a banner asks for a
  SteamVR restart if an old runtime answers).
- **Rails have names, not numbers.** Each rail is named for where it faces on the forearm,
  worked out from that Bracer's own fit (arm, roll, tilt, turn): Top (thumb side), Top-outer,
  Outer (back of the hand), Bottom-outer, Bottom (little-finger side), Bottom-inner, Inner (palm
  side), Top-inner. The names are used in the layout, the 3D preview, the handle's rail and every
  message. A small octagon beside each name shows which side it is.
- **Layout.** The Bracer unrolled: one row per rail, Top first; columns run along the arm as you
  see it held in front of you (left arm: wrist end on the right; right arm: on the left), marked
  "Elbow" and "Wrist". Choose a button, then an empty slot to move it there; or drag it: green
  fits, blue swaps with the button there, red has no room. Every button's place is written at
  once, so nothing else shifts. The selected button has Remove and its own artwork rotation.
  The old Rail picker, Slot list and Selected Button list are gone, and so is the need to unlock
  before arranging on the PC.
- **Add Buttons.** Modules and quick actions not on the Bracer are chips; one press puts each in
  the first free slot nearest the FrameWork button, and selects it. This replaces the Modules and
  Quick Actions switch lists.
- **Size and Spacing.** FrameWork Button Size, Other Button Size, Slot Spacing, All Button Rotation.

## 3D preview (PC)

- Every button shows: those on the far side faintly, and the arm's buttons faintly while the
  Bracer is retracted (they were hidden, so the preview often showed an empty body).
- Each rail's name is written past its elbow end.
- Drag a button onto a slot to move it, or onto another button to swap; the slots on the near
  side are marked while dragging. A press without moving still presses it.
- It opens facing the FrameWork button's rail; ‹ › turn to the previous or next rail by name.
- Drawn larger (about 35% at the default width).

## Repository

- 29 release zips, `HANDOFF_CLAUDE.md` (November 8) and the stale `SHA256SUMS.txt` (it listed the
  v1.0.13 files) moved to `/mnt/Data/FrameWork-archive/`. The unrelated `tf2vr-linux` clone moved
  to `/mnt/Data/tf2vr-linux` (its installed copy in `~/.local/bin` does not use the folder).
- `docs/` keeps the five current documents and a new index; 43 dated notes and the review images
  moved to `docs/history/`, with every link updated (all relative links resolve).
- README: the install steps used the v1.0.13 zip and its checksum file; they now copy the source
  tree, and uninstall runs from the folder installed from.

## Large files: how to split them

Sizes now: `main_ui.js` 5,743 lines, `frame_overlay.cpp` 5,258, `framework_gui.py` 4,479,
`server.py` 2,368. In order of value for the effort:

1. **`server.py` `rpc()`: 1,158 lines, 109 `if action ==` branches.** Replace the chain with a
   dispatch table built from each module (`cooling.py`, `devices.py`, `controls.py`,
   `vrsettings.py`, `customization.py` each register their actions). Each action becomes a small
   function that can be tested alone; adding an action stops touching one giant method. Low risk:
   the RPC names and replies stay the same and the existing tests cover them.
2. **`framework_gui.py` `Window`: 2,789 lines in one class.** Move the widgets (`ThemedSwitch`,
   `ResizeGrip`, `PowerMark`, `MovableCard`, `OverviewBoard`, `SettingsGroup`), `FrameBridge` and
   `FrameInstallDialog` to their own files, then each tab's builder and handlers (Dashboard,
   Utilities, Frame Controls, Settings → PC Companion, Tweaks) into a module per tab. The
   installer runs the app with `python3 -I`, which does not put the script's folder on the import
   path (a sibling import crash-looped the companion on 2026-11-17), so `install-pc.sh` must
   install a package directory and the entry point must add it to `sys.path`; `test_pc_install`
   needs to cover it.
3. **`main_ui.js`: one script, 283 functions, about 630 lines of CSS in a string.** It must stay a
   single script where it runs (injected into Steam's CEF, loaded by the native panel, the PC
   views and the preview iframe), so split the source and join it when installing: `ui/css.js`,
   `ui/core.js` (state, requests, render loop, the `node`/`setting`/`group` helpers), one file per
   page (Apps, Cooling, Diagnostics, Devices, Controls, Monitors, Customization, Tweaks, Settings,
   Bracer), joined in a fixed order by `install.sh`, `install-pc.sh` and the tests. The Bracer
   geometry (`cuffMath`, `cuffBasis`, `cuffRails`, `cuffPlan`, about 200 lines) is pure and
   mirrors `bracer::` in the native code: give it its own file and share test vectors with the C++
   so the two cannot drift. `render()` (198 lines) and `renderSettings()` (192) split by page/tab.
4. **`frame_overlay.cpp`: `WristMenu` 1,186 lines, `PanelPose` 1,137.** Split into units:
   `vulkan_upload`, `wrist_settings` (JSON read/write, testable on the PC without OpenVR),
   `laser_gate`, `panel_pose`, `wrist_menu`, with `install.sh` compiling them together. Do this
   last: every change needs a headset test.

None of these change behaviour; each is a refactor between test rounds.

### Done (same day)

| File | Before | After |
|---|---|---|
| `framework/server.py` | 2,368 | 1,218, plus `framework/rpc/` (7 areas, 108 actions) |
| `pc/framework_gui.py` | 4,479 | 437, plus `pc/pc_gui/` (11 modules) |
| `modules/dock_folders/main_ui.js` | 5,743 | built from `modules/dock_folders/ui/` (22 parts) |
| `native/frame_overlay.cpp` | 5,258 | 2,192, plus `native/overlay/` (5 parts) |

- **RPC.** Each action is a method marked `@rpc_action(names, which=…, locked=…)`; `ROUTES` maps
  names to methods and `FrameWork.rpc` dispatches through it. Checked against the old `if` chain
  for every action name × caller (1,509 cases, same branch, same permission error, same lock);
  `tests/test_rpc_routes.py` keeps the table's rules.
- **PC app.** Widgets, `FrameBridge`, `FrameInstallDialog` and shared helpers have their own
  modules; `Window` is assembled from one mixin per area (Dashboard, Files, Frame view, PC
  Companion settings, Updates, Theme, Service). `install-pc.sh` and `install-screens.sh` install
  `pc_gui/`; `test_pc_install` runs the staged GUI under `python3 -I`. An offscreen tour of all 27
  screens matched the pre-split app (differences ≤0.2% of pixels, the live readings).
- **Panel script.** One script where it runs, so `main_ui.js` stays committed as the built file:
  `python3 tools/build_main_ui.py` joins the parts (each marked `// ── ui/<part> ──`) and
  `tests/test_ui_build.py` fails while the two differ. Installers and loaders are unchanged.
- **Native.** Vulkan upload, PanelPose, the Bracer's settings, LaserGate and WristMenu are headers
  included where they were, so the compiler sees the same unit: object code and read-only data
  identical to the unsplit build. `install.sh` copies `native/overlay/` and passes
  `-Wno-subobject-linkage`; tests read the expanded source (`tests/native_source.py`).
  `main()` (about 1,860 lines) is still one function; splitting it changes code and needs a
  headset test.

## Not changed

- Native code. Rail names show in the headset's Settings → Bracers and the PC; labels painted on
  the Bracer itself in VR while editing would be a native change needing a headset test.
- The Frame service's remaining idle cost (per-request TLS to the PC) from the cleanup pass.

## Test checklist

1. PC → Dashboard: Bluetooth, Knocks and Capture Protection switches follow the Frame and change it.
2. PC idle: the tray app stays under 1% with the window open on any tab.
3. Frame Controls → Bracer: rail names match your arm (Top = thumb side; Inner = palm side) on both
   Bracers; the wrist end of the layout matches the arm.
4. Layout: choose then place; drag to swap; a red slot refuses; Add Buttons; Remove.
5. 3D preview: all buttons visible from any angle; drag a button to another slot; ‹ › by rail
   name; pressing the FrameWork button and an arm button still work (and mirror to the headset).
6. Headset → Settings → Bracers: the same layout works with the laser and by touch.
