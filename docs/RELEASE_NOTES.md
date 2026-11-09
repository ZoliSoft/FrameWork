# FrameWork v1.0.13 — curved attachment and resize handle clearance

- Attached panels now continue the selected window's rendered curve. FrameWork
  measures the cylinder SteamVR draws the window on and sits on the same arc
  with the same curvature, so it no longer looks tilted as the Dashboard grows.
- Top and bottom now follow the window's rendered edges, not SteamVR's nominal
  flat transform or the floating footer below the window.
- Windows that render flat keep the flat, edge-facing placement.
- Increased the gap beside the rendered window edge to 30 mm so FrameWork clears
  Steam's resize handle.
- The taskbar puzzle piece now shows the blue/purple gradient while toggled on.
- Unlocked layouts show a pencil on every app tile to change its name and icon.
- Custom app icons can be chosen when adding or editing an app, from installed
  icons or images in Pictures, Downloads, Desktop or Documents (or a typed path).
  The chosen image is copied into FrameWork's settings folder.
- Switching to an app that is already open from a FrameWork folder (such as the
  KDE desktop) now finds its window reliably.
- New Tweaks tab. With the optional FrameWork PC companion (`pc/install-pc.sh`)
  on a Linux streaming PC, it detects when Steam's PC Desktop capture gets stuck
  (black PC Desktop after a quick capture restart), offers a confirmed one-tap
  repair on the PC, and can keep SteamVR Status from taking focus, the most
  common trigger. The repair closes Steam, its runtime and SteamVR completely
  (other running games are left alone), relaunches Steam with its original
  flags, confirms it is up, then starts SteamVR so the Frame can reconnect.
- The PC companion stops KDE from asking which screen to share on every Steam
  start. KDE ties Steam's remembered choice to how Steam was launched (menu or
  autostart versus a terminal or service); the companion keeps the choice Steam
  saved valid for both, and the repair relaunches Steam the way KDE does.

# FrameWork v1.0.12 — rendered-edge attachment

- Attached panels now locate the visible right edge of the selected SteamVR
  window by intersecting its rendered surface. The reported flat transform
  placed FrameWork far beyond small windows and inside large curved windows.
- The panel follows that edge as the Dashboard changes size. Its rotation follows
  the curve gently, so the right side stays visible without turning sideways.

# FrameWork v1.0.11 — active-window fit and live streaming diagnostics

- Attached FrameWork follows the selected SteamVR frame, including Desktop and
  other app tabs with their own OpenVR surfaces. It uses the target's right edge,
  top, and bottom, and no longer rotates around SteamVR's curved surface.
- Reduced the attached side gap to 5 mm and aligned the Steam Dashboard's panel
  bottom with its floating footer when available. Rounded corners remain.
- Diagnostics reads both streaming connection paths directly from SteamVR's live
  status, without opening the details popup. Connection shows Wireless Adapter
  and Wi-Fi Connection status; PC Streaming shows their Quality, Packet Loss, and
  Ping. Removed the redundant Link row.
- System disk and user disk free space now appear on separate rows.

# FrameWork v1.0.10 — retain recent Steam streaming readings

- FrameWork samples Steam's expanded PC streaming indicator while it is visible,
  even before Diagnostics opens. If Steam closes the details popup when the panel
  opens, Diagnostics shows the last observation with its age for up to 30 seconds.

# FrameWork v1.0.9 — Steam streaming diagnostics and panel fit

- Diagnostics reads the Quality, Packet Loss, and Ping values displayed in Steam's
  expanded PC streaming indicator. Multi-Link connections remain separate: the
  Wireless Adapter and Wi-Fi connection each show their own readings. Samples are
  labeled live while the indicator is open; the last observation remains visible
  for at most 30 seconds with its age, then becomes unavailable.
- GPU load now reads the Frame's MSM DRM render-node load when available. User storage
  now measures the home filesystem rather than the small SteamOS root partition.
  Battery, CPU, memory, Wi-Fi, fan, and temperature values retain their named sources.
- The docked panel fits the Dashboard's changing visible height between its top and
  bottom bar, including the corresponding width and right edge. The panel uses
  transparent rounded corners to match the Steam Dashboard style.

# FrameWork v1.0.8 — optional Apps and Diagnostics

- Folder bars now show their total item count at the right edge.
- Settings now includes an Apps module switch. Disabling it hides the Apps page
  and restores original taskbar icons while keeping the FrameWork entry and
  Settings available to turn Apps back on.
- Added a heartbeat Diagnostics tab with read-only System Status and Connection
  cards. Readings come from the Frame's local power, CPU, memory, storage, fan,
  thermal, route, and Wi-Fi sources. Steam UI bridge status is shown separately;
  unverified PCVR stream metrics are marked unavailable.
- Diagnostics polls only while its page is open. The page and scroll position
  remain in place as values refresh.

# FrameWork v1.0.7 — Settings, Apps picker, Cooling, and attached-panel refinements

- Moved Ignored Apps to a collapsible card at the bottom of Settings, with
  Restore buttons sized to fit their labels.
- Matched the Add App ignore control to its row height. Ignoring an app keeps
  the picker open, preserves its scroll position, and does not close the native panel.
- Cooling sensor polling updates only its live readouts, leaving the curve
  editor and scroll position in place.
- The attached panel follows changes to the Steam Dashboard's height and
  orientation, while its vertical frame remains upright.

# FrameWork v1.0.6 — Full Cooling, Apps discovery, and panel spacing

- Added a Full Cooling preset that commands the Frame fan's maximum PWM value,
  98, at every temperature. Custom curve output now displays as a percentage
  of that maximum, with the existing charging and hot-temperature floors kept.
  Existing 30–55 Custom curves migrate to safe high-temperature points.
- Added Computer Streaming's Desktop and Steam tabs to Apps discovery while
  preserving their original Steam click behavior.
- The Add App dropdown has a small ignore control beside each item. Settings
  lists ignored apps and lets them be restored. Removed the bar-icon capture
  button from Add App.
- Reduced the native move-grip/header and Settings/resize clearances to
  approximately 16 px each.
- The root installer now waits through an initial stale controller status
  without printing a Python traceback before its successful health check.

# FrameWork v1.0.5 — grip clearance and Cooling profiles

- Fixed the native panel stylesheet cascade that let the later UI stylesheet
  erase the move grip and resize corner clearances. Header controls now start
  below the move grip; the Settings tab clears the resize corner.
- Added Stock, Quiet, Balanced, Performance, and Custom Cooling profiles. A
  compact in-panel picker and five-point editor display the resulting curve.
- Added a root-owned controller wrapper with one fan writer at a time. It runs
  Valve's stock controller for Stock mode and falls back to it on bad config,
  missing/invalid sensor data, fan alarm, or PWM readback failure. Custom curves
  cannot reduce the hot-temperature or charging safety floors.
- Added an optional root installer and `--restore-stock` command. Controller
  code lives under SteamOS's writable `/var/lib` partition. The normal
  FrameWork installer remains user-level.
- Frame check: Qt WebEngine measured 48 px between move grip and header, and
  56 px between Settings and resize. A timed Balanced profile set PWM 33 and
  tach changed from 8523 to 7091 raw; a timed Custom curve set PWM 37 and tach
  changed from 6632 to 7816 raw. Both tests reported no fan alarm and returned
  to Stock. Actual reboot behavior still needs a headset test.

# FrameWork v1.0.4 — optional Cooling readout

- Added a fan icon and **Cooling** tab to the right rail. Its **Fan Control**
  page shows live fan speed, PWM output, fan alarm, sampled temperature, and
  stock controller status using theme colors.
- Added a Cooling toggle under Settings > Modules. It is enabled on existing
  layouts and can be hidden without changing fan control.
- Registered Cooling as a built-in read-only module. The page polls only while
  it is visible; Valve's stock fan service remains in control.
- The command-line probe now distinguishes raw tachometer counts from the
  stock-scaled RPM estimate shown in Cooling.
- Documented the first active hardware test. PWM 55 coincided with a rise in
  tachometer reading; PWM 45 read back as 46 and did not change tachometer
  during the observed four seconds. Stock cooling was active after the test.

# FrameWork v1.0.3 — grip clearance and read-only fan probe

- Increased native panel clearance below the move grip and above the resize corner.
- Added `frameworkctl.py fan-probe` to report controller ownership, fan RPM/PWM,
  and named CPU/GPU temperatures. It reads sensors only and fails its baseline
  check if stock cooling is inactive or a Frame Fan override remains.

# FrameWork v1.0.2 — drag previews and interface sounds

- Removed the puzzle mark from the panel header. The native header now clears the
  top move grip, and the Settings rail tab clears the bottom resize corner.
- Unlocked folders drag from the name bar. Tap still expands or collapses them.
- Dragging shows insertion lines for app and folder ordering, highlights folder
  destinations, and displays a destination label before release.
- Subtle click, tab, and open/close cues use the browser audio engine. The new
  **Interface Sounds** setting persists and is on by default for existing layouts.

# FrameWork v1.0.1 — Apps rail and drag removal fixes

- The Apps grid tab starts the right rail. Settings sits at its bottom, and the
  puzzle mark in the header remains the application logo.
- The + app picker starts at **Select App...** and requires an explicit choice.
- Folder rename and removal live in the unlocked folder gear. Settings no longer
  contains folder actions. Folder removal asks for confirmation.
- App and folder drags now keep the trash visible through drop hit testing. Both
  light the trash on hover; removing assignments restores original icons.
- The native resize corner keeps its diagonal mark and uses the theme accent on hover.

# FrameWork v1.0 — folder layout and removal controls

- Unlocked folders show a rename gear and a left drag handle. Folder order is saved.
- App tiles can be dropped on a trash control at the bottom of the panel to remove
  their assignment; consolidated Dashboard icons return when available.
- The + page now creates apps or folders, with compact app and destination pickers.
  Folder creation is no longer in Settings.
- Settings no longer shows the long move/resize instructions. The text control reads
  **Text Size**. This source release awaits headset acceptance for the new interactions.

# FrameWork v0.1.0-dev15 — panel polish

- The bar puzzle piece is grey while closed and glows purple while open. The header uses
  a bracket to mark the active page; the dock and layout lock light up only when active.
- The Add app picker is a compact in-panel dropdown. Settings uses shorter folder actions,
  a single-row text size control, Reset Panel, and a confirmed Exit FrameWork action.
- The default native text zoom is 0.81 (two 0.9 steps smaller); old saved default zooms
  migrate to it. Scrollbars use theme tokens for blue and purple styling.
- Attached resize now recalculates the docked pose as width changes, keeping the panel
  anchored to Steam's edge throughout the drag.

# FrameWork v0.1.0-dev14 — fourteenth hardware attempt

### Changes after the thirteenth Frame test

- **Attach no longer tucks the panel behind the dashboard.** SteamVR draws the dashboard
  window curved around the wearer (while reporting curvature 0), so its right edge sits
  ~9 cm in front of the window's flat plane and turned ~24° toward the wearer. FrameWork now
  measures the real surface by ray-casting it near the right edge
  (`ComputeOverlayIntersection`), derives the curve, and places the panel along the same
  circle 2 cm past the true edge, facing the wearer like the window does. Measured on the
  Frame: 2.1 cm gap at the same depth as Steam's edge, identical top and bottom.
- This also fixes the height looking wrong when attached: the panel was further away than
  the window's edge, so it looked shorter even when its height matched. It still re-reads the
  window every 250 ms and follows moves and resizes.
- **Header:** the "FrameWork" title is replaced by the FrameWork mark (the puzzle piece in an
  octagon) in the top-left corner. Sub-pages keep a short title (Settings, Add app,
  Customize app).

# FrameWork v0.1.0-dev13 — thirteenth hardware attempt

### Changes after the twelfth Frame test

- **Clicks work again.** dev12 drew the panel into part of a larger texture; SteamVR maps
  laser hits over the whole texture, so every click landed in the wrong place. The texture
  now always matches the page exactly (mouse scale = page size). On a size change new images
  are made and the old pair is released two seconds later; re-layout while the corner is
  dragged is limited to every 150 ms.
- **Resize and move as before.** The edge handles are gone. The corner resizes freely in both
  directions when the panel is free, and only the width while attached (its height follows
  the Steam window). The top bar moves it.
- **Attach is a header button.** **|←** beside the lock attaches/detaches; it is lit while
  attached. The settings checkbox is removed.
- **Faster first open.** The native panel now starts as soon as Steam's bar is attached
  instead of on the first press, so the first press after an update or reboot no longer
  waits for Qt WebEngine. The service log records how long each press took.

# FrameWork v0.1.0-dev12 — twelfth hardware attempt

### Changes after the eleventh Frame test

- **Attach to the Steam window.** Settings → *Attach to the right side of the Steam window*.
  The native panel reads the corners of Steam's dashboard window from SteamVR
  (`GetTransformForOverlayCoordinates` on `valve.steam.gamepadui.main`) and docks 2 cm to
  its right, in the same plane, top-aligned and as tall as it. Every 250 ms while open it
  re-reads them, so moving or resizing the Steam window moves and resizes the panel. Its
  width is kept as a proportion of the height and it renders at Steam's text scale (720 CSS
  px tall), so it scales together with Steam. Moving it with the top bar detaches it.
- **Independent width and height.** New right-edge and bottom-edge handles; the corner now
  resizes both directions independently instead of keeping the shape. Free-standing panels
  keep a constant pixel density, so resizing adds room instead of stretching content.
  *Smaller*/*Larger* change the panel size and new *Text smaller*/*Text larger* change
  the content scale. Older saved placements (width only) still load.
- The texture is allocated once at 1200×1200 and the panel uses its top-left region
  (`SetOverlayTextureBounds`), so resizing never reallocates images SteamVR may be reading.

# FrameWork v0.1.0-dev11 — eleventh hardware attempt

### Changes after the tenth Frame test

- **Settings persist across updates and restarts.** Consolidation was being switched off
  and saved whenever the service started or Steam's pages disconnected (every update).
  The saved choice is now never changed by FrameWork; while no menu is reachable the bar
  simply shows originals, and hiding resumes when the menu returns.
- **SteamOS system keyboard.** The FrameWork-drawn keyboard is removed. Tapping a text
  field asks SteamVR to show its keyboard for the panel (`ShowKeyboardForOverlay`); typed
  text is applied to the field as it changes and on Done.
- **No duplicate launches.** Tapping an open program brings its window forward through
  Steam's frame focus action instead of launching. Taps while a program is still starting
  (30 s) do not launch again. A window that appears after a FrameWork launch belongs to
  that program even if its title does not name it.
- **Close from FrameWork.** Open programs show a × and a window count. Close runs the
  same "Close" action as Steam's taskbar item for each of the program's windows.

# FrameWork v0.1.0-dev10 — tenth hardware attempt

### Changes after the ninth Frame test

- **Grouped apps no longer flash on the taskbar when launched.** The service now gives the
  bar the launch-menu program names, so the bar recognises a new program window itself
  (same title rule as the service: exactly one program must match). With consolidation on,
  a new window belonging to a grouped program is hidden inside the bar's MutationObserver
  callback, which runs before the browser paints, instead of after a 700 ms scan delay and
  a service round trip.
- Program icons are sent to the bar for every grouped program, so a window shown while
  consolidation is off gets its icon on first scan.

# FrameWork v0.1.0-dev9 — ninth hardware attempt

### Changes after the eighth Frame test

- **Launch-menu programs persist.** FrameWork reads the same list Steam shows under
  **+ → Launch program** (`SteamClient.Apps.ScanForInstalledNonSteamApps`) from Steam's
  SharedJSContext page over the existing loopback CDP port, and launches entries with
  Steam's own `LaunchNonSteamApp` using the command line Steam returned. Tiles are keyed
  by the program's `.desktop` file, so they keep their icon and stay launchable after the
  app closes.
- **Running windows map to their program.** The bar reads each window's Steam tab title
  (e.g. "New Tab - Chromium") and matches it to exactly one program. Adding a running
  window saves the program; tapping a running program focuses its window instead of
  starting a second copy; consolidation hides the running window's bar icon even though
  its gamescope window number changes on every launch (the blank-slot report).
- Saved dev8 tiles for gamescope windows migrate to the matching program.
- Program icons share the native panel's icon budget, so the panel state stays under the
  pipe limit.

# FrameWork v0.1.0-dev8 — eighth hardware attempt

### Changes after the seventh Frame test

- Move and resize marks now match Commander's cards: a centred bar grip at the top
  (grey, purple while pointed at or held) and the two-stripe bottom-right resize corner.
  Hit areas are larger than the marks for laser use. The four-arrow header icon is gone.
- A second press of the puzzle piece while the native panel was starting made the service
  also open the old in-dashboard panel inside Steam's main page. Presses during start-up
  are now ignored; the dashboard panel is used only if the native panel cannot run, and it
  is closed whenever the native panel answers.
- Steam dashboard squashed: on the Frame, Steam's main dashboard page was laid out at
  750×713 device pixels inside its 1920×1080 window (it measured 1280×720 CSS earlier the
  same session). It stayed that way with FrameWork stopped. FrameWork uses only
  `Runtime.evaluate`/`addBinding` and never resizes Steam windows; the trigger has not been
  identified. Restarting Steam/SteamVR restores the size. Report if it recurs.

# FrameWork v0.1.0-dev7 — seventh hardware attempt

### Changes after the sixth Frame test

The sixth test confirmed the native panel appears and drag and drop works. It reported
three problems, addressed here:

- **Flashing on hover, click, and drag.** Captured frames were verified opaque on the
  Frame; the flash came from `SetOverlayRaw`, which replaces the overlay texture on each
  call so SteamVR briefly shows the scene behind. The helper now copies frames into two
  persistent Vulkan images and hands them to SteamVR with `SetOverlayTexture` (raw upload
  remains as a fallback). Frames with any transparency are never shown, and the page
  background is opaque.
- **Text fields did not accept the headset keyboard.** The offscreen panel cannot receive
  system keyboard input, so text fields now open a keyboard drawn inside the panel
  (letters, shift, numbers, symbols, backspace, clear, space, Done), clicked with the laser.
- **Panel too large, fixed in place.** Default width is 0.48 m at 0.85 m (was 0.90 m
  at 1.15 m). A move handle and a resize corner follow the controller while held;
  settings has Smaller/Larger/Reset. Size and gaze-relative position are saved to
  `~/.config/framework/native_panel.json` and restored on the next open.
- On the Frame (scripted, no headset): Vulkan texture path active, in-panel keyboard
  typed into the Add form and `add_member` received the name, size/reset buttons
  emitted placements, drag and hold still work, the helper exits cleanly.
  Controller-following move/resize needs real controllers and was not exercised.

# FrameWork v0.1.0-dev6 — sixth hardware attempt

### Changes after the fifth Frame test

- The taskbar control has a transparent, borderless background while closed. Its
  current highlight appears while open or hovered.
- Header controls use blue/purple SVG artwork inside octagons, matching the base
  icon. App images sit inside matching octagonal frames.
- The global + opens one form to choose a running app, destination, and optional
  display name. Per-panel and per-folder Add buttons are removed.
- Unlocking the layout enables drag placement within a row, into a folder, or back
  into Panel apps. A long press selects a tile without launching it; its gear opens
  rename and remove actions. Arrow controls and member renaming in settings are gone.
- The fifth hardware test showed the previous Steam-page panel failed to appear over
  Desktop, games, and utilities. This build adds a standalone OpenVR overlay with
  an offscreen Qt WebEngine renderer. It uses the existing validated service actions
  through a private pipe and carries Steam thumbnails into the native panel.
- Review fixes before the sixth test:
  dropdowns were replaced with tap-to-choose buttons because Qt draws `<select>`
  popups in a separate window that the OpenVR texture never shows; tile movement now
  uses pointer events only because HTML5 drag is cancelled by Qt's offscreen platform;
  the overlay sets `VisibleInDashboard`, `MakeOverlaysInteractiveIfVisible`, and smooth
  scroll flags; it opens in front of the wearer's gaze (yaw only) instead of being
  head-locked; scrolling and SteamVR quit are handled; the keyboard reopens on re-tap
  and survives a re-render; native thumbnails share a bounded size budget.
- On the Frame, the updated helper compiled without warnings and a scripted test drove
  its controller-mouse path: unlock, 0.8 s hold (gear shown, no launch), and a drag
  onto a folder (drop highlight, `place_member` sent, tile moved).
- On the Frame, the native renderer compiled, opened an OpenVR texture, loaded the
  actual FrameWork panel, handled a synthetic Add-button click, and closed. Its
  behavior with headset controllers still needs a live acceptance test.

### Demonstrated on hardware before this update

- User-only installation, preflight, and both Steam UI injections succeeded.
- Left-side running apps were discoverable and opened from folders.
- The previous icon toggled the panel on the dashboard. The fifth test confirmed
  it did not show the panel over other apps.

### Still to test on the Frame

- Drag and long-press behavior with Steam's VR pointer input.
- The new Add form, tile gear, SVG artwork, and closed-state bar appearance.
- Immediate consolidation and recovery of original icons if the UI disconnects.
- Native overlay visibility over Desktop and games, controller events, keyboard
  entry, and memory/performance overhead in the headset.
- SteamOS update survival, latency, and sustained performance.

FrameWork remains a developer preview. The installer checks both injections and
rolls back to the previous release if activation fails.
