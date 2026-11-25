# FrameWork v1.1.1-beta.5

Current development priorities and implementation status: [master roadmap v0.6](docs/FrameWork_Master_Roadmap_v0.6.md).

FrameWork is an independent Steam Frame customization platform. This release provides
an **installable user-space service, built-in module registry, and Panel and Folders
prototype**. It is not affiliated with Valve or Framey.

**Status: v1.1.1-beta.5 beta source (tagged on `dev`; updates from the PC app); hardware acceptance remains open.**
The newest local release tag is v1.0.21. See the [November 12 state review](docs/history/STATE_REVIEW_2026-11-12.md)
for live configuration, deployment gaps and validation results.

The sixth build installed on the Frame; its native panel appeared and drag and drop
worked. Later builds made the panel movable and resizable
(remembered between sessions), added persistent launch-menu programs, and use the
SteamOS system keyboard for text. See docs/RELEASE_NOTES.md for each build.
The native panel in v1.0.17 showed a visibility regression on the headset. Since v1.0.21,
the installer builds and prefers the native panel when dependencies exist; the Steam
dashboard fallback remains available. The native panel and detachable Command Bar have
further docking and resize changes in v1.0.22 that still need headset acceptance.
It cannot guarantee SteamOS update compatibility,
reliable taskbar selectors,
Steam controller navigation, or no performance impact. Those are release acceptance
tests. Preserve the ability to remove the service if the UI is changed by an update.

## CachyOS/Linux workstation companion

On a workstation with PySide6 WebEngine/WebChannel and SSH access to the Frame, run
`bash pc/install-pc.sh steamos@frame`. This installs the existing capture-recovery
service plus a **FrameWork PC** app launcher and system tray icon. The optional SSH
argument pairs the Frame with the PC service; omit it if already paired. Opening
the launcher raises the existing tray window.

The Dashboard page shows capture, Steam and SteamVR state and offers a confirmed
Steam + SteamVR restart. Its cards, and those in Utilities and Settings, can be
reordered from the centered bar grip; a placement marker shows where each card
will land. **Frame Controls** embeds the headset
configuration UI in the same window. Panel and Bracer controls stay in the primary
interface, with their interactive VR representations in a resizable area on the right.
The former Monitors tab is removed. **Settings → FrameWork** contains the headset's
complete Settings module; **Settings → PC Companion** holds desktop connection,
installation, folders and combined backups. **Tweaks** has a top-level tab.
Bracer controls now fit a transparent octagonal apparatus, place buttons on any of
its eight faces, and optionally enable a separately configured apparatus on the
other arm. **Fit**, **Buttons**, **Panel** and **Behavior** keep those controls together.
Monitors support independent requested rates up to 144 FPS, primary-display priority
and secondary caps backed by local work and measured Steam connection budgets.
See [bracer controls and monitor limits](docs/history/BRACER_AND_MONITOR_LIMITS_2026-11-19.md)
for the 120 FPS ultrawide path, Multi-Link behavior and hardware acceptance limits.
The shared UI is prepared before the window appears so
opening its tab does not recreate the window on Wayland. Commands travel over SSH to a private socket in the
FrameWork service; VR Link settings are there. The **Utilities** tab sends text
clipboard content in either direction, browses PC and Frame transfer folders side
by side, transfers selected files (including ZIPs, icons and videos) with the
arrows between them, creates folders, deletes selected files or folders after
confirmation, and saves a ZIP of Frame and PC logs under `~/Documents/FrameWork/Logs`.
Enter each transfer folder directly above its file list on the desktop; press Enter
or Go to apply it. The Frame-side Settings page can also set both folders. The
window, tray and desktop
icons follow the Frame's active palette. The header shows live Frame connection
and an exact battery percentage beside four diagonal 25% sections; the Frame
Control Strip uses the same battery display. Changes made in the desktop Frame
controls apply immediately; changes
made on the Frame are checked every five seconds.
Closing the window restarts the lightweight tray service to release Qt WebEngine's
browser memory. The hidden tray does not load Frame controls until the window opens.

The desktop Dashboard cards can be dragged by their centered top bars and resized
independently in width and height from the lower right corner. They wrap when the
window is narrow. Cooling uses one fan-profile dropdown, including named profiles
saved on the Frame. Settings → PC Companion → Frame Connection opens the guided Frame
installer only when selected. An unreachable Frame or stopped service reports an inline
connection message. Enable Developer Mode on the Frame, set the `steamos` password,
enable SSH, and authorize this PC's SSH key first. The readiness check verifies
the session, build dependencies and Steam UI before enabling Install. The PC
installer fetches the latest numbered GitHub release for a first Frame installation,
then sends that source to the Frame and pairs the PC companion. At every desktop window
launch, FrameWork checks GitHub release metadata against the installed Frame and PC
versions separately. Each available update has its own dismissible banner and guided
dialog. The dialogs show step progress; the PC dialog prompts for an application
restart after it stages the files. Settings → PC Companion → Frame Connection → Check for updates
repeats the check and restores any dismissed offer. The Dashboard cards' lower-right
resize grips use the same two diagonal strokes as the Frame panel.

To disable Monitors completely, open **Settings → FrameWork → General → Monitors**
and turn off both **Frame Integration** and **PC Capture Service**. The same controls
are in the Frame's Settings module. The PC capture switch is also under
**Settings → PC Companion → Monitors**, where it works with the Frame offline.
Capture and uploads stop while monitor layouts remain saved. Quit SteamVR normally
to release the remaining monitor resources; the disabled helper exits before opening
OpenVR on subsequent sessions. Frame Integration off stops its monitor tracking and
controller subscription. See [resource costs and validation](docs/history/COMPANION_POLISH_2026-11-19.md).
Settings → Directories sets the PC and Frame roots for Transfer, Logs,
Boot_Videos, and Splash Images. Both installers create the default tree under
`~/Documents/FrameWork`; splash PNGs reside in `Splash_Images`. Custom boot videos and splash images use their matching
Frame folders; the Diagnostics card can open the PC Logs folder.
FrameWork's Diagnostics page and the desktop Frame Connection card also check for
known competing services and fan-service overrides. A fan ownership conflict
blocks custom Cooling changes and is shown for review; FrameWork does not stop
another application automatically.

`systemctl --user status framework-pc.service framework-pc-gui.service` checks both
workstation services. Frame theme/configuration control needs working SSH to the
address in Settings; the PC capture and restart page remains local if SSH is down.

Multi-monitor Screens starts with an on-demand environment check. In the PC desktop
terminal, run `python3 pc/screens_probe.py` from this checkout (`--json` prints the
full receipt). M0 passed in the user's desktop session. The first single-monitor
helper is now implemented in source, with an opt-in native build, local controls
and SteamVR session lifecycle. See [Screens M1](docs/history/MULTI_MONITOR_M1.md) for build,
enable and headset acceptance steps. The user confirmed visibility and controller
Arrange. [Multiple physical monitors](docs/history/MULTI_MONITOR_M2_PHYSICAL.md) now add PC
Screens controls, per-monitor locks, saved placement, show/hide and scaling.
[Revision 10](docs/history/MONITORS_REVISION_10_2026-11-17.md) fixes monitor GPU-device switching, adds bend grips and more direct placement/pointer control, simplifies Monitors, and adds module ordering in Settings → Buttons.
The [Monitors interaction update](docs/history/MULTI_MONITOR_INTERACTION.md) adds a standalone
Panel/Bracer module, controller mouse input and joystick scrolling, dynamic virtual
displays (eight active displays total), curvature and Panel/Command Bar docking.
The new input/docking paths need headset acceptance. Named layouts, virtual-output
removal/resolution presets and DMA-BUF remain future work.

[Monitor revision 25](docs/history/MONITORS_REVISION_25_2026-11-19.md) gives virtual displays
distinct portal identities and current input-region mappings, corrects joystick
scroll direction, and adds **Keep Visible in Games** and
**Enable Monitors with Passthrough** controls. Approve the renamed FrameWork sharing
requests after the update loads. Coordinate-safe virtual input uses libei 1.6 and
a compatible RemoteDesktop portal; unsupported input is reported in Monitors.

The older Frame-to-PC HTTP channel still uses a bearer token without encryption,
so private clipboard, log and general file transfer are not exposed through it.

## Install on the Frame (fish-compatible terminal commands)

0. Developer Mode must be enabled; use the `steamos` user. Remove other fan controllers
   before installing the optional Cooling controller. Do not expose the debugger on the LAN.
1. Use the PC companion's guided installer (Settings → PC Companion) for the latest tagged release,
   or copy a source tree from your desktop:

   ```sh
   git ls-files -z | tar --null -T - -czf /tmp/framework.tgz
   scp /tmp/framework.tgz steamos@frame:/home/steamos/Downloads/
   ```

2. SSH into the Frame and install (all commands work when the interactive shell is fish):

   ```sh
   ssh steamos@frame
   mkdir -p ~/Downloads/FrameWork && cd ~/Downloads/FrameWork
   tar -xzf ../framework.tgz
   python3 frameworkctl.py preflight
   bash ./install.sh
   ```

3. Diagnose the installation:

   ```sh
   python3 ~/.local/share/framework/current/frameworkctl.py doctor
   systemctl --user status framework.service --no-pager
   journalctl --user -u framework.service -n 60 --no-pager
   ```

### Cooling profiles

Run `python3 ~/.local/share/framework/current/frameworkctl.py fan-probe` on the Frame.
It reads the stock controller state, raw tachometer count, stock-scaled RPM
estimate, raw PWM feedback, and named CPU/GPU
temperatures. It does not change fan speed. The command reports a failed baseline
while the stock service is inactive or a Frame Fan override still owns it.
The optional **Cooling** rail tab presents live readings and a profile picker.
Profiles are Stock, Quiet, Balanced, Performance, Full, and Custom. Full commands
the fan's maximum PWM setting (98). The Custom editor shows output as a percentage
of that maximum at 40, 55, 70, 80, and 90 °C; the controller interpolates between
points. Percentages describe controller output, not measured RPM. Its safety rules
require PWM 30–98, at least 78 by 80 °C, 98 by 90 °C, and at least 40 while
charging. Disabling Cooling selects Stock. Saved profiles only
take control after the optional root-owned controller is installed:

```sh
sudo bash ./tools/install-cooling-root.sh
```

The installer validates stock ownership, installs an override for Valve's fan
service, restarts it, and rolls back on failure. The wrapper runs Valve's stock
controller for the Stock profile and on invalid config or sensor faults. To
restore the original service command:

```sh
sudo bash ./tools/install-cooling-root.sh --restore-stock
```

Run the restore command before uninstalling FrameWork if you installed Cooling.
The user-level FrameWork installer itself does not require root or change fan control.
The first brief active test and its observed readings are recorded in
[`docs/COOLING_FIRST_TEST.md`](docs/COOLING_FIRST_TEST.md). The one-shot helper
is `tools/cooling_smoke.py`; it is a development diagnostic, not an installed
fan controller.

### Diagnostics

The optional Diagnostics page reads GPU load from the Frame's MSM DRM render-node
debugfs when available, and measures both the SteamOS system and user filesystems. CPU,
memory, battery, fan, temperature, route, and Wi-Fi readings show their actual
sources. The PC Streaming card reads Quality, Packet Loss, and Ping directly from
SteamVR's live streaming status for the Wireless Adapter and Wi-Fi Connection, even
when Steam's details popup is closed. Readings older than 30 seconds are unavailable.

`preflight` is read-only. It requires one reachable main page, one reachable bar page,
the expected bar DOM landmark, and no debugger listener exposed beyond loopback.
The installer repeats this check, then waits up to 30 seconds for the service and
both UI injections to become healthy. If that check fails, it restores the previous
FrameWork release and service unit (or removes the new installation). Run the
preflight while the Steam dashboard is running. A failed check is a request for a
dashboard snapshot and selector review, not a reason to enable new debug forwarding.

The service attempts to attach only to Steam's local CDP port `127.0.0.1:8080`.
Its optional native OpenVR panel uses Qt WebEngine and a private child-process pipe; it does
not open a network port. The installer builds the native panel whenever the Frame has the
build dependencies. Set `FRAMEWORK_NATIVE_OVERLAY=skip` to keep the dashboard fallback.
It does not enable developer debugging,
forward ports, or install packages. If the FrameWork button doesn't show,
use `doctor` before changing anything.
No SteamVR restart is performed by the installer. If preflight or health checks fail,
restart SteamVR using its own interface and rerun the installer after reviewing the
diagnostic output.

### Using the FrameWork panel

1. Select the **two nested octagons** in Steam's bottom bar to
   open the panel. Select it again to close it. Hovering shows **FrameWork**. The
   control is grey while closed and glows purple while open. The native renderer is
   preferred when installed; the Steam dashboard panel is its fallback. Visibility and
   controller input over Desktop, games and other utilities still need headset acceptance.
   The native panel appears in front of where you are looking when it opens and stays
   fixed in place. Point and pull the trigger to select; scroll with the thumbstick/trackpad.
   Tapping a text field opens the SteamOS (SteamVR) system keyboard for the panel; the
   text appears in the field as you type. Select **Done** on that keyboard when finished.
   **Move:** hold the bar at the top centre of the panel and point where it should go;
   scroll while holding to push it away or pull it closer. **Resize:** hold the corner at the
   bottom right; when the panel is free it changes width and height independently.
   Settings → Interface has **S/M/L** choices for Icon, Text, Clock and Battery Size,
   plus panel reset controls in Settings.
   The panel reopens at the same size and the same position
   relative to where you are looking.
   **Attach:** the **|←** button beside the lock docks the panel to the right of the
   active SteamVR window, with its top and bottom edges aligned; the button is lit while
   attached. The panel follows that window when it moves or is resized. Its width and
   content scale with the window, and the corner changes only its width. Select **|←**
   again, or move the panel with the top bar, to detach it. The choice is remembered.
2. **Panel apps** are shown at the top. Select a folder to expand its contents in
   the same panel; select it again to collapse. The **Apps** grid at the top of the
   navigation rail returns here, and the gear at the bottom opens Settings. Settings
   can put the rail on either side of the panel.
3. Select the global **+** at the top. Choose **App** or **Folder**. For an app, open the
   app and destination dropdowns, optionally give it a display name, then select **Add app**.
   The list holds running dashboard items, including Computer Streaming's Desktop
   and Steam views, plus every program in Steam's own **+ → Launch program** menu
   (Chromium, SteamOS Desktop, …), whether or not it is running. Use the small
   **−** beside an entry to hide it from this list.
4. Tap an app's icon tile to invoke its existing taskbar action. A launch-menu program
   keeps its icon after it is closed. While it is open its tile shows a blue line (and a
   count when it has several windows) and a small **×** that runs Steam's own Close for its
   windows. Tapping it brings its window forward when running
   (a short blue line under the tile) and otherwise launches it the same way Steam's +
   menu does. Other tiles without a running match are disabled. Tiles saved by dev8 for a
   running program window (whose ID changes every launch) convert to the program automatically.
5. Use the **lock** at the top of the panel to unlock rearrangement. Drag a tile before
   another tile to reorder it, or drop it onto a folder or panel area to move it. Drag a
   tile onto the trash control at the bottom of the panel to remove its assignment and
   restore its Dashboard icon when available. Drag a folder by its name bar to change
   folder order, or select its gear to rename or remove it.
   The insertion line and destination label show where an item will land. Folders dropped on the
   trash ask for confirmation before removal.
   Hold a tile for about half a second to select it without launching; its small gear
   opens a form to rename or remove it. Lock the layout again when finished.
6. **Consolidation is OFF by default.** Enabling it hides the original bar icons for
   all assigned, currently matched apps immediately. Turn it off to restore them.
   The choice is saved and kept across restarts and updates. While no FrameWork menu
   is reachable (Steam's bar or dashboard page disconnected and the native panel closed),
   originals are shown again temporarily; hiding resumes when the menu is back.
7. Settings manages consolidation, ignored apps, interface sounds, and panel controls. Use
   **Ignored Apps → Restore** to return an entry to the Add App list. Sounds are on
   by default and can be turned off with **Interface Sounds**. One initial **Utilities** folder exists.
   **Exit FrameWork** asks for confirmation, then stops the service until the next login
   or a manual start.
   Moving an unavailable saved tile does not require its app to be running.
8. Settings are stored at `~/.config/framework/layout.json`; `.json.bak` keeps a
   previous valid state. Panel size/position is in `~/.config/framework/native_panel.json`
   (delete it to return to the default). These files live outside the Steam UI browser cache.

**Important behavior:** Running dashboard icons and Steam's launch-menu programs can be
added. A launch-menu program stays launchable while closed. Other unavailable items remain
in the panel or their folders and show as unavailable rather than launching arbitrary programs.
The battery/status controls on the right are no longer offered as folder candidates.
If Headset Battery was assigned in an early build, unlock the layout, hold its tile,
and remove it through the tile gear.

### Safe recovery / stopping

```sh
systemctl --user stop framework.service
```

Expected: original icons are restored, the native panel closes, and FrameWork's
bar button disappears.
In case of a service crash, browser-side watchdogs expire after about 18 seconds
without a heartbeat, remove FrameWork controls, and restore original display styles.
If Steam has removed or replaced its DOM, restoring the page resets injected state.

To completely remove FrameWork code and service while **retaining the saved layout**:

```sh
cd ~/Downloads/FrameWork   # the folder you installed from
bash ./uninstall.sh
```

Use `bash ./uninstall.sh --purge-data` to also erase the saved FrameWork layout.
Neither command changes fan control or writes to the OS root partition.

## If something fails

1. Stop FrameWork (command above). Verify native Steam operations still work.
2. Run `python3 frameworkctl.py preflight` from the extracted package to check Steam
   targets and debugger listeners. If installation succeeded, run the installed
   `frameworkctl.py doctor` to check both injections. If preflight blocked the
   install, the installed `current/frameworkctl.py` does not exist yet.
3. Generate a **read-only dashboard structure snapshot**:

   ```sh
   python3 frameworkctl.py snapshot
   ```

   The output defaults to `~/Downloads/FrameWork_dashboard_snapshot.json` and contains
   UI structure/labels, not the browser's URL or credentials. **Review before sharing**:
   application names may be present.
4. Review logs: `journalctl --user -u framework.service -b -n 150 --no-pager`.
5. Please note the SteamOS build, SteamVR build, and any competing services reported by Diagnostics.

When SSH lacks the user D-Bus session, activation fails and the installer rolls back.
Re-run the installer **from a logged-in Steam Frame desktop session as `steamos`**.
Do not run installer with `sudo`, and do not enable lingering or modify user bus
system-wide for this prototype.

## Technical design

- **Core:** Python 3 stdlib (no third-party Python packages, no external requests).
- **Extensibility:** built-in module manifest/registry; third-party code loading intentionally disabled in v1.0.
- **UI:** `dock_folders` modules run in the Steam main and bar CEF UI contexts.
- **Transport:** loopback-only, restricted CDP websocket; no network listening sockets.
- **Persistence:** JSON schema v1, input validation, atomic filesystem writes, backup.
- **Integration:** additive DOM controls, native icons left in place until optionally
  hidden by CSS, original activation via existing DOM click handlers.
- **Safety:** Chrome/Steam update mismatch fails closed (does not group unknown icons),
  settings maintained independently; local watchdog releases hidden icons.

FrameWork does **not** guarantee that Valve's unsupported internal DOM structure will
remain unchanged. A future major SteamOS update could need a selector repair. This is
why headset acceptance remains required for this v1.1.1-beta.5 development build.

## Local test commands (development computer)

The panel script `modules/dock_folders/main_ui.js` is built from its parts in
`modules/dock_folders/ui/` (one script where it runs; one file per page in the source). Edit the
parts, then run `python3 tools/build_main_ui.py`; `tests/test_ui_build.py` fails while the two differ.

The service's RPC actions are in `framework/rpc/` (a module per area, each action marked with
`@rpc_action`), and the PC app's window is assembled in `pc/framework_gui.py` from `pc/pc_gui/`.

```sh
python3 tools/run_tests.py          # everything CI runs: static checks, Python and JavaScript suites
python3 tools/run_tests.py bracer   # only suites whose name contains "bracer"
python3 tools/screenshot_pc.py /tmp/shots   # PC window screenshots for UI review
```

The panel script's tests are `tests/test_ui_*.mjs` by area, sharing the fake DOM in
`tests/helpers/main_ui_dom.mjs`.

## License

FrameWork is free software under the GNU General Public License, version 3 or (at your option) any
later version: see [LICENSE](LICENSE). It comes without any warranty. The parts that come from other
projects, and what FrameWork uses, are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Source references

- Steam Frame Debugging: https://partner.steamgames.com/doc/steamhardware/steamframe/debugging
- Framey: https://github.com/chaosfox26/framey (read-only research; not bundled)
- steam-frame-nix: https://github.com/lhns/steam-frame-nix (runtime patch architecture reference)

FrameWork is independently written and does not incorporate Framey source files. No Valve binary or copyrighted proprietary resource is bundled.

[Monitors revision 11](docs/history/MONITORS_REVISION_11_2026-11-17.md) adds reliable padlocks, movement without automatic rotation, Grip rotation/ceiling tilt, persistent monitor pictures and responsive pull/push bending.

[Monitors revision 12](docs/history/MONITORS_REVISION_12_2026-11-17.md) restores handles/input during Dashboard visibility, adds independent drag docking and monitor height snapping, simplifies menus, and restores PC Apps consolidation with a headset-library startup default.

[Monitors revision 13](docs/history/MONITORS_REVISION_13_2026-11-18.md) adds trigger-based padlocks, immediate drag release outside Framework, docking previews, and independent Panel/Command Bar transfers between monitors and Steam Dashboard.

[Monitors revision 14](docs/history/MONITORS_REVISION_14_2026-11-18.md) adds linked screen edges with shared curvature, wrist rotation, theme-aware controls, smooth attachment following, quick hide, and Stop/Resume Desktop Sharing.

[Monitors revision 15](docs/history/MONITORS_REVISION_15_2026-11-18.md) routes buttons through the top grip, makes rotation Grip-only, speeds up push/pull, retains the Command Bar during undocking, and moves handles outside attached content.

[Monitors revision 16](docs/history/MONITORS_REVISION_16_2026-11-18.md) supports analog Grip, removes the header card, adds curved centered group controls, makes linking explicit, and corrects top-mounted Panel pointer mapping.
