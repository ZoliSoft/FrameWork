# Monitors interaction update — November 17, 2026

Revision 13 adds reliable controller-trigger padlocks and unified monitor/Steam drag docking with a preview outline; see [revision 13](MONITORS_REVISION_13_2026-11-18.md). Revision 12 restores interaction during Dashboard/passthrough visibility, adds independent drag docking and breakaway height matching, and simplifies Monitors. See [revision 12](MONITORS_REVISION_12_2026-11-17.md). Revision 10 adds bend grips, direct ray-hit desktop input, faster depth/rotation controls, shared Vulkan resources and simpler menus. See the [revision 10 crash diagnosis and receipt](MONITORS_REVISION_10_2026-11-17.md). Revision 9 introduced dynamic virtual displays and cross-runtime docking. **Monitors** is its own module in the Framework Panel
and Bracer, with its own rail button. The internal `screens` identifier remains
stable for saved layouts and existing API clients.

## In VR

Open **Monitors** on the Panel or Bracer. Choose one active display, then use visibility, placement lock and docking controls. Width, curvature and tilt are under **Fine Adjustments**. Workspace controls and Add Virtual Monitor remain available. The PC app also has a Monitors page.
The Bracer offers its new module once while preserving existing button order;
removing it deliberately is remembered.

- Point at a monitor picture and pull the trigger to click or drag desktop windows.
  Scroll with the joystick while pointing at the window. SteamVR scroll events
  are supported, with a joystick fallback and deadzone.
- Hold the top handle to move the monitor, or the bottom-right handle to resize.
  Source aspect ratio and curvature are preserved. Moving keeps the current orientation. While holding the top, squeeze Grip to rotate/tilt; use the stick for depth/turn, or tilt/turn with Grip held. Pull either side bend grip toward you to curve the screen or push away to flatten it. Tap its padlock to lock placement.
  Locked monitors still accept desktop input and explicit width controls.
- Click ownership follows the pressing controller. Another hand or monitor cannot
  release or steal a held click. Hiding, tracking loss, recenter,
  capture closure and normal quit release held buttons.
- Add Virtual Monitor creates another output while the existing monitors stay
  connected. Confirm the new output in the PC sharing dialog, reachable through
  the physical desktop view in VR. Requests are serialized. Up to eight active
  displays are supported in total, counting physical and virtual outputs.

The helper combines the portal RemoteDesktop and ScreenCast interfaces in each
capture session. It requests pointer permission only, not keyboard or touch.
Approve pointer access in the PC sharing dialog on the first revision 9 session.
Combined sessions use their own rotating restore tokens so older display-only
tokens remain intact. If RemoteDesktop is absent, display-only capture remains
available. An existing session cannot gain pointer permission without its next
normal SteamVR start. Portal approval and virtual output behavior follow the
desktop's policy; no privileged input device or extra OpenVR client is created.

Use **Settings → Buttons** to move Panel and Bracer modules earlier or later. Panel Settings stays at the end; the Bracer also retains its existing show/hide switches.

## Curvature and docking

Curvature ranges from flat to 35% of a full cylinder (126 degrees), in five-point
steps through the side grips or fine controls. Width is arc length and height follows the source aspect ratio.
Handles follow the rendered curve.

Drag the Panel to a monitor or Steam window's side or top, or the Command Bar to
its top. Release when the placement outline appears. Top positions are left, center
or right for both surfaces. Drag away to undock in place. Components can
attach independently to different monitors; menus offer the same alignments.
Docked surfaces follow monitor movement, resizing, tilt and curvature.

Resizing gently matches the displayed height of nearby, similarly facing monitors.
Continue dragging to pass through the snap; arbitrary sizes remain available.
Monitor pictures, handles and aimed desktop input remain available during Dashboard
and passthrough visibility. Input still requires desktop sharing permission.

The Panel and Command Bar run on the Frame; monitor overlays run on the PC.
A measured rigid transform maps between their standing tracking spaces. Hold your
head and a visible controller still briefly to calibrate. Three consistent samples
and matching controller positions are required. Calibration is never saved across
runtime sessions or origin revisions. Recenter, stale tracking or a lost connection
invalidates it. Hidden/unavailable targets hide their docked surfaces; native targets
expire after 750 ms without a fresh update. Bracer controls remain independent.
See [the docking contract](MULTI_MONITOR_DOCKING.md).

## Build and load

`pc/install-screens.sh` atomically stages the PC helper, companion, GUI and controls.
It does not restart an OpenVR client. Headset changes are built in a separate release
before activation. Quit PC SteamVR normally before switching the headset release,
then restart the PC companion/GUI and start SteamVR normally. Never kill and manually
relaunch a connected monitor helper: VR Link tears down shared textures on disconnect.

Automated checks cover pointer mapping/ownership/releases, joystick scrolling,
combined portal permissions, eight-display lifecycle and restoration, rendered curved
edges, origin alignment/recenter handling, Panel/Bracer controls and normal Quit.
These checks use fake VR/portal services. Physical headset acceptance of the new
input/docking paths and performance with many displays remains required. Named
layouts, virtual-output removal/resolution presets and DMA-BUF remain future work.
The user has separately confirmed the preceding lock/resize, Dashboard transition
and NVIDIA compositor crash fixes.

## Revision 15 interaction

Use Trigger on the top grip for placement. Only holding Grip permits wrist
rotation; releasing Grip preserves yaw, pitch and roll. Hand push/pull is amplified
at 3× depth response, and the stick adjusts distance more quickly. Streamed
controllers without a legacy joystick also use overlay scroll events for depth.
Lock/link/hide use regions of the same broad top input surface as the move grip.

With both sides updated, the Panel and Bar use the ordinary configured gap beside
the monitor. Monitor controls move outside the attached content instead of leaving
a handle corridor between it and the screen. A detached Bar retains its own page
and releases its dock binding as soon as a move starts, preventing a long drag from
being hidden by the old monitor's tracking timeout.
