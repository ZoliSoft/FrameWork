# FrameWork hardware acceptance

FrameWork is **not accepted** until these checks pass on an actual Steam Frame (and, for the PC
companion, the streaming PC). Every check is reversible and leaves other applications working.
Passing unit tests, CI and SSH health checks are receipts, not acceptance: the
[roadmap](FrameWork_Master_Roadmap_v0.6.md) keeps the two apart.

## How a session works

The checks are grouped into short sessions (10–20 minutes, one area each), so acceptance can
happen whenever the headset is free. Run one session at a time, in any order; Updates first is
useful because it installs the build under test.

Results are recorded in [ACCEPTANCE_RESULTS.md](ACCEPTANCE_RESULTS.md), one line per check per
try, with the date and the installed build:

    tools/acceptance.py record P-04 pass "docked on both sides of a tilted window"
    tools/acceptance.py record B-07 fail "laser stayed on after looking away"
    tools/acceptance.py status          # each session: passed, failed, not yet tried
    tools/acceptance.py list B          # the Bracer session's checks and their last result

A check is accepted when its latest result is a pass. A later change to its area re-opens it
(the roadmap says which). If a check fails, record it, then take a snapshot before anything else:
`python3 ~/.local/share/framework/current/frameworkctl.py snapshot` on the Frame, and review
`~/Downloads/FrameWork_dashboard_snapshot.json` before sharing it.

## U · Updates and installation (PC app; headset not needed)

- **U-01** An install from the PC app passes "Checking Steam access on the Frame" (preflight: both
  Steam targets and the bar landmark found, no debugger listener off the Frame's loopback).
- **U-02** FrameWork installs and runs as `steamos` without sudo; the service starts with no
  user-bus errors. No Valve root files change and no new network debug port opens.
- **U-03** With both devices out of date, the banner offers **Update Both**: the Frame updates
  first with each stage shown live, then the PC companion, which restarts last and reopens its
  window saying the new version is installed and running.
- **U-04** Frame-only and PC-only offers name only the out-of-date install; Dismiss hides an offer
  until a newer release; Check for Updates finds it again.
- **U-05** **What's New** (banner and Settings → PC Companion) shows every release's notes since
  the installed version, in the app's colours.
- **U-06** Update Channel: Stable offers only stable releases; Beta also offers betas; switching
  checks again at once. A stable release replaces the betas before it.
- **U-07** A Frame update whose native code is unchanged shows "Reusing the native helpers" and
  finishes about 20 seconds sooner; the Panel, Bracer, Controls and clipboard all work after it.
- **U-08** An interrupted Frame update (Wi-Fi off or the Frame asleep during the build) leaves the
  previous release running, and the next try succeeds.
- **U-09** After a PC companion update, `~/.local/share/framework-pc.previous` holds the version it
  replaced (the installer restores it by itself if the new one does not start).

## P · The Panel in the headset

- **P-01** The Steam bar shows one FrameWork button with two themed, nested octagons and no separate folder buttons.
  Hovering shows `FrameWork`; it has no outer border when closed and is lit only while open or
  hovered. Presses alternate open and closed. It opens as the navigation rail alone (no tab marked
  open), whatever was open last; choosing a module slides the Panel out of the rail, and a second
  tap on that tab or its ✕ folds it back. The PC app's VR Preview does the same.
- **P-02** The Panel appears at once on the first press after an update or a reboot, over the
  Desktop, a game and another utility in turn, without switching dashboards.
- **P-03** Controller click, long press, drag and scroll work, scrolling in the expected direction;
  text fields open SteamVR's system keyboard (no FrameWork-drawn keyboard).
- **P-04** Hovering, clicking and dragging never make the Panel flash, show the scene behind it or
  overlap Steam. It opens in front of you and stays put when you turn your head, with the
  dashboard open and closed.
- **P-05** Free Panel: the top bar moves it, the corner changes width and height independently,
  Text Size and Reset Panel work, every control is clickable at any size, and size and position
  are the same after closing, reopening and restarting SteamVR.
- **P-06** |← docks the Panel to the right of Steam's window (same top and height, button lit) and
  it follows when Steam's window moves or resizes; the corner then changes only the width. On a
  tilted or curved window, on each side, through PC Desktop and taskbar-only streaming and repeated
  taskbar summons, alignment, gap and pointer hits stay right with no drift. |← again or dragging
  the top bar detaches it.
- **P-07** A second tap on the open module's tab collapses the Panel to its rail (kept through
  hide/show and restart). Opening a module slides the Panel out of the rail and closing slides it
  back, smoothly, with no empty or half-drawn frames (also in the PC app).
- **P-08** With one of the PC's tabs (Desktop, Library, Settings) selected in the SteamVR
  Dashboard, the Panel and Command Bar step aside and come back on any other tab; Settings →
  Panel → Hide Over PC Tabs off keeps them.
- **P-09** Switching modules and opening dropdowns respond at once in the headset.
- **P-10** Customization's theme cards keep all four colour dots inside at every Panel width
  (headset and PC app).
- **P-11** The gear opens Settings, Back returns, × closes; Settings shows four tabs.

## F · Folders and apps

- **F-01** An existing folder and a newly created one both appear; a folder expands and collapses
  in place without replacing the page.
- **F-02** The global + offers app, destination and optional display name in one form, and also
  creates folders; there are no per-folder or per-panel Add buttons, and Settings does not create
  folders.
- **F-03** Add an app to the Panel's apps without a folder, and two others to two folders with a
  custom name; all persist after closing the Panel and restarting the service. Hold a tile: a
  themed gear appears and renames it.
- **F-04** Refreshing thumbnails or reopening the dashboard keeps memberships, despite Steam's
  changing `cachebust` values. Unavailable items are disabled.
- **F-05** Tapping a tile brings an open app forward without a second copy, repeatedly and while it
  is still starting; its × closes it as Steam's taskbar Close does.
- **F-06** Steam's + → Launch program entries (Chromium, SteamOS Desktop) are offered even when
  closed; a closed Chromium tile keeps its icon and launches it.
- **F-07** Use the padlock immediately to the left of **+** in the Apps header. Unlocked: folders show a rename gear and drag handle; reordering folders and tiles,
  dropping a tile on a folder and moving it between folders persist. Short taps still open apps.
  Locked: drag and customization controls disappear.
- **F-08** Dragging a tile to the trash removes it from FrameWork, and its Dashboard icon returns
  when consolidation is on.
- **F-09** Consolidation on: matched originals hide at once, a grouped program's icon never
  appears on the taskbar (not even briefly) and leaves no blank slot. Starting or stopping other
  apps changes nothing; consolidation off returns every original at once. It stays on through an
  update and a Steam restart.
- **F-10** The PC's Desktop, Library and Settings tabs can be grouped and Hide Original Icons hides
  them.
- **F-11** Disconnecting the main panel or stopping FrameWork returns every hidden original;
  closing a grouped app updates its tile without affecting the app.

## C · The Command Bar

- **C-01** Detach the Command Bar, move it, change its width with the end handle, return it and
  detach it again; pose, width and dock persist across closing the Panel and restarting the
  service. Return Command Bar recovers it; each window-top position and full width work.
- **C-02** Panel and Command Bar resize independently, narrow and wide, following the controller
  smoothly with a consistent curve; every control stays clickable.
- **C-03** Icon, Text, Clock and Battery sizes persist; the clock follows Steam's format; battery
  percentage, charging and plugged-in marks match the actual power state.
- **C-04** Audio and microphone sliders change the default PipeWire devices live, mute reads back,
  and absent devices say unavailable.
- **C-05** The notification count and list match Steam; View opens the right place, Dismiss asks
  for a second tap, Mark All Read works. Only one of the notifications, audio and streaming cards
  is open at a time.
- **C-06** The streaming card shows single- and multi-link quality, loss and ping with themed
  pips; Start targets the chosen reachable host; Stop asks first and ends the stream; offline hosts
  are not offered.
- **C-07** Turning each Command Bar item and Hide Migrated System Tools off returns the matching
  Steam controls, as does the UI disconnecting or FrameWork stopping.

## B · The Bracer

- **B-01** Show This Bracer puts the FrameWork button on the chosen arm; Primary and Secondary each
  keep their own buttons, fit and FrameWork button.
- **B-02** The FrameWork button extends the arm's buttons and retracts them; an arm button opens
  its module on the panel above, at its size and text size.
- **B-03** Closing a module (its button again, ✕, or from the PC preview) leaves the arm out; only
  the FrameWork button retracts it.
- **B-04** Retract When Out of View retracts everything about 1.5 s after the wrist turns away;
  Retract After retracts after its time with no module open, never while one is open or a button
  is touched.
- **B-05** Touch input and the laser both work, with the Panel open too; text fields open
  SteamVR's keyboard.
- **B-06** In a game, seeing the Bracer does not freeze the game's controllers: SteamVR's laser
  takes them only while pointing at FrameWork, and pointing away gives them straight back.
- **B-07** Edit Bracer arranges the Bracer by hand in the headset, and the layout (named rails,
  choose then place, drag to swap) matches the PC's editor.
- **B-08** The PC's Bracer preview mirrors the headset (Mirror in the Headset), Buzz finds the
  controller it is on, and the preview keeps facing the Bracer after fit, arm or rail changes.
- **B-09** Cost: `tools/perf_suite.py` with the Bracer folded and open shows no sustained
  frame-time regression (record the numbers in the note).
- **B-10** Edit Bracer, turned on from the Bracer's own Edit / Lock button and from Settings, shows
  the four-arrow handle every time; it starts on the Bottom-inner rail of either arm and faces you
  wherever the arm is held, with its Lock button and guide upright. Handle Rail opens its list in
  the headset's Settings and on the PC.
- **B-11** Easy Setup → Mirror to Secondary (or Mirror Primary on the secondary) puts the other
  Bracer on the other arm as the mirror image of the primary: where it sits, its body and handle;
  its buttons stay.
- **B-12** The FrameWork button's nested octagons show no black bars, folded and open, on both arms
  (it now stands 2 mm off the cuff; if bars remain, note the angle and whether Edit Bracer is on).

## K · Controls

- **K-01** With Controls on, aux presses one to five times and hold each run their own action;
  turning Controls off, exiting FrameWork or `frameworkctl.py aux-restore` gives the button back
  to SteamVR.
- **K-02** Calibrate each knock kind (record ten, check, Undo); calibration buzzes once if a knock
  counted and twice if not, with the reason shown. Twice and three-times knocks run their actions.
- **K-03** A game set to ignore knocks ignores them.
- **K-04** Headset taps (when on) run their actions, and a knock is not also counted as a tap.
- **K-05** Passthrough switches once per press, confirmed against SteamVR, in a game and in
  SteamVR Home; a failed action buzzes three times.
- **K-06** Twenty seconds of motion record to Logs.

## M · Monitors (while streaming from the PC)

The milestone checks are in [MULTI_MONITOR_DESIGN.md](MULTI_MONITOR_DESIGN.md#milestones); these
are the ones the headset decides.

- **M-01** Physical PC monitors show as floating screens while streaming; games and FrameWork keep
  normal input.
- **M-02** Arrange, lock and dock the screens; layouts persist.
- **M-03** Add and remove virtual displays at each size preset; they disappear when the session
  ends, including after the companion is killed.
- **M-04** The Monitors module works the same in the Panel and on the Bracer.
- **M-05** Placement: quit and restart SteamVR; every monitor reopens where it was. Add a virtual
  monitor; it opens in front of you, beside (not over) the ones shown. After a new playspace or a
  reset of this one, the monitors open in front of you, arranged as before; **Bring In Front of
  Me** in Monitors does the same at any time.
- **M-06** Bend a single monitor and a linked row of three with the handle on either end: both
  ends curve in equally and the middle stays where it was, without repositioning.
- **M-07** The button row (move, add, hide, lock, remove, link, FrameWork) sits below each monitor
  or linked group and is never covered by a Panel or Command Bar docked on top.

## T · Theme, startup video and splash

- **T-01** Preview Ember, Cancel, then Apply: the Panel and the bar control use the chosen colours.
  Create and name two custom themes, change a colour with the picker, restart FrameWork: both
  remain. Deleting the active theme makes Classic active.
- **T-02** Apply System-Wide with a non-Classic theme: within seconds the dashboard, taskbar, a
  menu, a tooltip, the keyboard, the volume popup and SteamVR settings follow, legibly; switching
  themes follows; off (or Classic) returns Steam's own look everywhere; it returns after a
  FrameWork restart and goes when FrameWork exits.
- **T-03** Owned Points Shop movies are listed under Owned; Download and Preview plays while the
  current choice stays; Set plays at a cold boot; Remove download returns to Steam's default.
- **T-04** Custom boot videos: save a folder, add a WebM, preview it with sound, Set it, see it at
  a cold boot; removing it returns to Steam's default on a second boot.
- **T-05** Splash Screen: Logo and Background pickers, Preview at each text size, Save and Remove;
  the splash shows at a cold boot.
- **T-06** Passthrough tint and content matching and each Chaperone control visibly change
  SteamVR, read back and restore; text, bounds and keyboard stay readable with HEV and High
  contrast themes.
- **T-07** Customization → Keyboard: Theme the Keyboard on, then each style, roundness and
  opacity, and a chosen highlight colour, show on Steam's headset keyboard (open it from a text
  field); Use Theme Color follows the theme again; off brings back Steam's keyboard exactly.
  Pointed-at key and Pressed key: each colour shows on the key the laser is on and on a key while
  it is pressed; Use Highlight follows the highlight again. In the PC app, the roundness and
  opacity sliders, the switches and the theme change the preview as they move.
- **T-08** A boot video or splash image named with capitals inside (for example
  `FrameWork_HEV_Logo.webm`) is listed as "FrameWork HEV Logo", not "Framework hev logo".

## V · The Visor

- **V-01** Settings → Visor on: hold both grips and L3 + R3 for 2 s; a ring fills smoothly (no
  flashing) below the middle of the view, then interaction turns on (sound, accent edges) and the laser reaches the Visor
  only. The same chord turns it off; left unused for 20 s it turns off by itself. With interaction
  off, pointing at the Visor in a game shows no laser. Holding the chord perfectly still completes
  it too (the log says "Visor chord completed").
- **V-02** Change the chord (for example right A + B) and the hold (Instant, then 1.0 s): the new
  chord works and the old one does not; Instant turns on as soon as the buttons are down.
- **V-03** Command Bar at Top: its top edge stays put and the volume card opens downward; at
  Bottom, its bottom edge stays put and the card opens upward. Its buttons work by laser while
  interaction is on; the clock and battery cards do not show while it does.
- **V-04** Panel at Right: the FrameWork button waits at the right; clicking it opens the Visor's
  own Panel beside it, rail first, the rail next to the button and the tops level; a module opens
  toward the middle. The button stays; clicking it again, or interaction turning off, closes it.
  At Left it opens rightward with the rail on its left. The Panel module's Opacity applies to it.
  Its grip moves it (with the button), locked or not. The Panel in the SteamVR dashboard is not
  touched: open there at the same time, it stays where it was.
- **V-05** Everything stays fixed in view as the head turns, and there is no Follow setting. Turn the Command Bar off: the clock and
  battery cards appear at their places.
- **V-06** Visor Edges: moving Sides, Top or Bottom shows a frame at the edges for about four
  seconds, and the Panel button, the Command Bar and the cards move out to them; at your own
  limits each stays fully in view (its outer edge on the frame), at the sides and in the corners.
- **V-07** A card's Visible set to Look: the Look group reports Eye tracking is working once the
  headset is on (Waiting with Eye Tracking off in Settings → General). The card shows after looking
  into its zone (the card and its Look Zone degrees round it, inside the edges) for the Look For
  time, stays for Stays For after looking away, and shows throughout while interaction is on.
  Looking just outside the zone does not show it. The same during a game.
- **V-08** PC app → Frame Controls → Visor: the Visor's settings, and beside them a map of the
  view that matches the headset: the edges' frame, each module where it appears, its corners on the
  frame where the headset puts them (the Panel at its side, cards in their corners, clock and
  battery in the Command Bar while it is on, the bar at its real size) and, for Look modules, their
  zones, inside the frame. It follows changes made in the headset.
- **V-09** Free placement: drag a card on the PC map; it moves there in the headset and Place shows
  Free (x°, y°); it cannot be dragged past the edges. Choosing Free in Place keeps it where it was.
- **V-10** Move Modules (or `visor_unlock`): every module and the edges' frame with the zones show
  in the headset and interaction turns on; point at a module, hold the trigger, move it, let go: it
  stays there, Free, and the PC map agrees. A click without moving does not move it, and on the
  FrameWork button opens the Panel. A dot shows where the Visor sees you look. Switching it off, or
  interaction turning off, locks it.
- **V-11** Look Zone: the slider grows a Look module's zone on every side (the headset shows the
  zones for about four seconds); dragging one side of a zone on the PC map changes that side only.
- **V-12** Eye tracking calibration (Visor → Look → Calibrate): a target shows at thirteen places
  in turn (middle, corners and sides near the edges' frame, four between) inside the frame;
  looking at each until it moves ends with "Calibrated: looks were off by X° on average, now Y°"
  (", with a curve" when a curved fit was clearly better). A dot then shows where the Visor sees
  you look for 10 seconds: it should sit where you look at the top corners and the top middle as
  well as the bottom ones. Afterwards a Look module shows when you look at it, and Move Modules'
  gaze dot sits where you look. Reset returns to the uncorrected gaze; Cancel stops part way,
  changing nothing.

## D · The PC companion

- **D-01** Closing the window leaves the tray (the window's process ends); the tray menu's Open
  FrameWork brings it back. With Keep Running in the Tray off, closing ends FrameWork PC. Opening
  FrameWork PC from the app menu with nothing running starts the tray with the window open.
- **D-02** The window reopens where it was closed and at its size (KDE: until the next login; after
  it, at KWin's place with its size).
- **D-03** Dashboard, Utilities and Settings cards: twelve-column placement, resize, collapse and
  persistence; Frame Controls embedded; unavailable Frame or PC states are clear.
- **D-04** Two-way clipboard; transfers of several files up to the size limit with progress,
  Cancel, Resume, SHA-256 check, Replace / Keep Both / Skip, nested browsing, confirmed deletion,
  and a full disk handled cleanly.
- **D-05** Get Logs makes one ZIP with the PC/Frame incident timeline; splash images live in
  `Splash_Images` and only valid PNGs are accepted.
- **D-06** Backups: save and restore a Frame backup with confirmation (layout and placement return,
  retention bounded, no tokens); combined and PC-only ZIPs restore with the Frame unavailable;
  malformed, oversized and partial archives are refused; restore keeps a before-restore copy.
- **D-07** Pair Again replaces the token and certificate and the Frame keeps working.
- **D-08** Kept connections: the Frame holds its connections to the PC instead of reconnecting;
  after a PC companion restart it reconnects by itself.
- **D-09** Automatic repair of a stuck Desktop capture (when turned on) restarts Steam and SteamVR
  only after 20 s stuck, never during a game, and records whether it helped.
- **D-10** Streaming-only settings: in the headset with no stream, Multi-Link, foveated area and
  sharpening, sharpening, highlight, eye-tracking sharing and OSC are shown read-only with a Not
  streaming note (eye tracking, dominant eye and dominant-eye-only stay editable); starting a stream
  makes them editable within a refresh. In FrameWork PC all of them can be changed at any time
  ("Applies to the next stream"), and neither section says the PC companion is unreachable. One
  changed with SteamVR closed on the PC is there once SteamVR has been running for half a minute.
- **D-11** With the Frame off or asleep, Frame Controls still opens the Panel, Bar, Bracers and Visor
  (preview and settings) and Settings → General from what the Frame last sent; changes made then
  (eye tracking, modules, sounds and Monitors included) show at once, are kept across closing the window, and reach the Frame by themselves once it answers (Settings
  in the headset shows them; a refused change is named in the window's message).
- **D-12** With the Frame off or asleep, FrameWork PC opens in the Frame's last theme; the window,
  tray, taskbar and app launcher icons are the spiral octagon in that theme's colours, also right
  after an update. Changing the theme with the Frame on changes all of them.

## R · Persistence and recovery

- **R-01** Closing and reopening Steam's UI keeps folder names and memberships.
- **R-02** Restarting SteamVR: FrameWork reattaches and restores its bar button.
- **R-03** Rebooting the Frame: the service starts by itself and the layout is unchanged.
- **R-04** Restarting the FrameWork service restores the UI without affecting other services.
- **R-05** Killing the daemon: hidden icons return after the watchdog expires.
- **R-06** `uninstall.sh` removes FrameWork without removing Steam or other files and keeps the
  layout; reinstalling brings the layout back.
- **R-07** After a real SteamOS or SteamVR update, the sessions above still pass (record which).

## X · Cooling (needs the user's sudo for the root controller)

- **X-01** Update the root controller through the privileged installer with stock recovery
  available; `/var/lib/framework-cooling/` matches the source.
- **X-02** One fan writer; named profiles save, select and remove; Custom floors; Stock restore;
  disabling Cooling. After a reboot the intended profile and ownership hold.
- **X-03** Conflict, sensor, config and fan-feedback faults, controller or service failure and
  watchdog recovery restore stock, with sustained thermal readings recorded.
- **X-04** Performance profiles (Stock, Responsive, Balanced Battery, Battery Saver) apply,
  `perf_suite.py` records which was active, and stopping restores the hardware's limits.

## Q · Performance

- **Q-01** VR compositor frame times, CPU and RAM with FrameWork on and off, in a demanding local
  VR game and over a PC stream: no sustained regression beyond normal variance.
- **Q-02** Idle cost: the Frame service near its last receipt (2.1% of a core, November 20) and
  the PC tray near 0%; observer and injection loops log no repeated errors.

## Known open risks

1. Programmatic clicks may not fully reproduce Valve's VR input and overlay semantics; P-03,
   B-05 and B-06 are the real checks.
2. Nodes added to Steam's React-managed bar may conflict with future Steam UI reconciliation; R-07
   after each Steam update.
3. Consolidation (off by default) and migrated system-tool hiding (on by default) are separate;
   F-09 and C-07 check each one's restoration.
4. SteamOS updates keep home data, but that does not replace testing updates (R-07). Factory
   resets are not covered.
5. The root Cooling controller is updated only through its privileged installer, separately from
   FrameWork's own updates (X-01).
