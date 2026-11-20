# Bracer touch release, adjustable handle and PC controls recovery

## Changes

- Touch button moves settle on a stable rail/slot for 800 ms, tolerating hand jitter. Pulling away from the cuff or staying over an invalid landing cancels the move and restores its original slot. A finite timeout also prevents a move from remaining held indefinitely.
- Tracking loss cancels pending touch holds immediately and active carries after 500 ms. Locking and applying settings clear the interaction state. Button holds also clear when their surface goes out of view.
- Removed the **Move Bracer** quick action. Existing layouts accept and discard its old rail entry, placement and artwork rotation without rejecting the remaining layout. Unlock the bracer and use its movement handle to move the apparatus.
- **Frame Controls → Bracer → Fit → Handle** controls the handle's rail, position along the arm, outward offset and rotation, independently for each arm. The Lock button and editing guide follow this handle. The guide can be hidden and the handle can be reset. Body Fit and Saved Position have separate tabs.
- The PC preview supports free drag rotation, Shift-drag roll, arrow-key rotation and Reset View. Right-drag can start over a preview button. These camera controls do not change the headset's fit or saved layout.
- PC controls tolerate opening before the first settings reply. Initial failed reads retry even if the Frame's state serial has not changed; concurrent refreshes coalesce. A reply received before JavaScript is ready does not mark the page loaded. Heartbeat startup runs before selecting the initial page.

## Validation

- All 41 Python test modules passed in separate processes: 484 tests, 22 optional skips. The final desktop recovery refinement subsequently passed all 36 GUI tests, including a reply delivered before JavaScript loads. The combined run encountered a Qt teardown crash; isolated module runs completed.
- All seven JavaScript test files passed, including delayed startup/reconnection and preview drag, roll, keyboard and reset without headset writes.
- Real native interaction fixture passed for both arms: slot jitter, cross-rail moves, withdrawal cancellation, tracking loss, Lock/apply release, timeout and all eight handle faces.
- Geometry fixture passed, including distance from the tapered cuff surface.
- All 36 actual WebEngine module layouts passed across both arms and two panel sizes.
- Actual PC Window and FrameBridge recovered from a simulated initial outage using live, read-only SSH state replies. Panel settings, Bracer handle controls and preview rotation rendered without horizontal overflow.

## Installation

PC interface and bridge updates are installed. The installer preserved monitor helper PID 1790927, revision 27, capture state and monitor configuration.

Headset sources and compiled binary are staged at:

`/home/steamos/.local/share/framework/releases/v1.0.22-bracer-touch-handle-20261119-224925`

The live overlay PID 67139 was left running. A user service activates this release after the Frame's next normal SteamVR exit; a reboot also uses the staged current release. Handle settings and touch behavior need that activation. The desktop preview and connection fixes are available immediately.

The preceding release is `v1.0.22-bracer-orientation-20261119-215443`. Deployment receipts and verification results are stored under `/tmp/framework-bracer-touch-*` on the PC and `~/.local/share/framework/bracer-touch-handle-update-20261119.json` on the Frame.

Physical interaction comfort still needs the user's in-headset check; automated fixtures do not reproduce their hand tracking or arm posture.
