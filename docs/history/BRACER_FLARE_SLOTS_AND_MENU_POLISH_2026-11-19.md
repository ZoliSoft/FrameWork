# Bracer flare, slots, quick-actions, and menu polish

## Behavior

The Bracer's **Fit** tab has separate Wrist Radius and Elbow Flare controls.
Flare adds 0–10 cm to the elbow-end radius without changing the wrist end.
The PC preview and native transparent shell form the same tapered octagonal
body. Button positions, surface normals, touch tests and laser drop previews
follow the tapered faces. Overall Scale still applies to the whole apparatus.

Buttons now snap to numbered slots centered on each of the eight rails.
The grid pitch is at least `max(railStep, max(size, railSize) * 1.08)`;
the available body length is divided evenly into whole slots. Default sizing
provides seven slots per rail. Both PC and VR placement snap to the same grid,
and occupied drops are rejected with a red landing indication. There is no
sideways placement control.

Saved free positions migrate to slots. Geometry, spacing and size changes keep
each button's preferred slot where possible and relocate conflicts to nearby
free slots. This fixes the Large preset being rejected when its old positions
overlapped. If the apparatus cannot physically hold the selected buttons, the
change is rejected with instructions to widen/lengthen it or remove buttons.

**Bracer → Buttons** separates Placement, Modules and Quick Actions. Launcher
and arm-button size presets sit alongside slot spacing and placement. Available
quick-actions are:

- **Edit / Lock Bracer**: toggle position locking.
- **Move Bracer**: unlock and pick up the entire apparatus using the pressing
  controller. A PC-preview invocation unlocks the body handle instead.
- **Return to Default**: restore the saved position, preserving button sizes
  and body fit; use the starting position if no Default Location is saved.
- **Toggle Panel**: show/hide the main panel, restoring it first if stowed.

Quick-actions can be added independently on either arm and use the same slots,
touch/laser editing, theme, press feedback and persistence as module buttons.

The monitor header's FrameWork mark now follows fresh panel-open state from
the Frame: muted while closed, colored while open on that monitor's linked
workspace. Other workspaces remain muted. Feedback expires after 750 ms without
fresh session-bound state. Opening/closing from the monitor plays the normal
Interface Sounds cue after the toggle completes, respecting the sound switch.

General settings now separates Interface, Modules, Apps and Monitors. Panel
navigation settings link to the Bracer button controls instead of duplicating
them. The PC controls pane no longer repeats the preview pane's status card,
and editing instructions are shorter. The PC preview stays on the right.

## Validation and installation

- 480 Python tests ran successfully, with 21 optional skips.
- 39 native monitor tests passed using isolated fixtures, including rendered
  header color changes, state expiry, input ownership and runtime lifecycle.
- All seven JavaScript test files passed; the main UI file has 16 tests covering
  slot snapping, occupied drops, both Large presets, quick-action selection,
  flare persistence, general settings navigation and independent arm settings.
- The native bracer fixture checks tapered-face normals and laser landing on
  all eight rails, touch geometry, quick-action dispatch, large-size placement,
  and cached cuff updates without creating a live OpenVR connection.
- Offscreen companion rendering at 1400×920 and 880×740 had no page overflow.
  The tapered preview and compact controls were visually inspected.
- `git diff --check` passed.

PC UI installed; monitor helper revision **27** staged. The existing revision
26 helper (PID 1495575) continued capturing during installation. Display source
identities, rate preferences, visibility and pin settings were preserved.

Frame compilation succeeded in the separate release
`v1.0.22-bracer-flare-slots-20261119-205818`. Its service waits for normal Frame
SteamVR exit before activating it, or the selected release loads at next boot.
The active overlay PID 2969 was preserved. This release includes the preceding
cross-monitor drag, bracer editing and capture-work fixes.

The native changes need normal SteamVR restarts on their respective devices.
Physical headset acceptance of flare fit, touch placement and monitor cues is
still pending activation; the automated tests do not establish felt latency or
resolve the earlier headset hang.
