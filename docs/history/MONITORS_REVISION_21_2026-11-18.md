# Monitor workspace revision 21

Revision 20 rotation is preserved. Revision 21 adds workspace controls, vertically linked rows, per-screen resolution, an Accessibility wrist rail, and desktop input fixes.

## Controls and appearance

The existing monitor header overlay now contains a quick-add + immediately left of Move and a separated FrameWork puzzle button to the right of Link. FrameWork opens the Panel beside that monitor through the existing authenticated PC/Frame channel. Header actions use both overlay mouse events and fresh physical Trigger edges; duplicate event paths share the existing debounce/consumption logic. Quick-add counts existing virtual screens and respects the eight-screen limit.

The header is 1536 × 128 at 1.44 m, maintaining its original density and 12 cm physical height. The Move pill remains 8 cm wide. There are still seven control overlays per monitor. The intersection mask includes only actual control regions; transparent gaps are not input targets. Resting marks use the theme text color, active marks use the accent, and the FrameWork mark uses the blue/accent gradient. Locked and linked state colors follow the same palette.

## Desktop and Command Bar input

The physical headset input reader now includes Trigger click/value and thumbstick axes. Trigger uses 0.5/0.45 hysteresis; Grip retains revision 20's 0.1/0.05 thresholds. Packets remain role-specific, source-session-bound, sequence-checked and leased for 500 ms against the receiving runtime's echoed monotonic clock. Older helpers still receive Grip-only packets.

A desktop drag no longer releases immediately when SteamVR masks action state. It ends on a reliable release, overlay release, tracking/visibility loss, or a 750 ms input outage. Captured drags continue to screen boundaries when the ray leaves the picture. Repeated unchanged/tiny pointer updates are suppressed.

An optional XCB cursor observer uses asynchronous read-only root-pointer queries. Physical cursor movement or a physical button press yields VR pointer ownership. Tremor does not reclaim it; a deliberate ray sweep after a short quiet period, Trigger press, or scroll does. Only VR-owned buttons are released. If XCB is unavailable, stationary-pointer suppression remains available. Actual Wayland/Xwayland cursor observation and controller handoff still require in-headset acceptance testing.

Command Bar mouse events at all placements are mapped from the actual world hit through its curved/cropped surface. Physical Trigger fallback now covers every visible detached Command Bar, with source freshness/replay checks and a single synthetic press owner. The headset also reports ray distances to visible Framework surfaces, so the PC ignores monitor/control hits behind a closer Framework surface. These distances require no cross-runtime positional transform.

## Resolution

Monitors offers the app's themed resolution picker per screen. Physical monitors use only KScreen-advertised modes, matched by unique desktop position; ambiguous/missing identity cannot change another display. Virtual monitors renegotiate their existing PipeWire stream at 720p, 900p, 1080p, 1440p, 3440 × 1440, or 4K. Virtual choices persist by capture source identity in `screens_resolutions.json` and are restored during negotiation.

KDE 6.8.2 is installed on this PC. KDE's virtual-output resizing fix shipped in 6.8.0: https://bugs.kde.org/show_bug.cgi?id=512620 . No real resolution was changed during validation.

The capture path accepts changing dimensions, clears pending old frames, and keeps each frame's dimensions together through upload. Vulkan image replacement uses the existing shared-device retirement mechanism. Pointer logical dimensions update with the stream's scale.

## Vertical links

Top/bottom edges can snap and link explicitly. Snapping alone never enables linking. Links now support four directions and preserve the old horizontal file format. A group with vertical links offers a 0–60° Vertical bend control in Monitors. It hinges linked rows inward about their shared edge, retaining horizontal cylindrical curvature, group motion and scale. This is a shell made from tilted rows, not a mesh that curves each screen on two axes; that assumption was stated while awaiting the user's optional clarification. Vertical bend is unavailable on groups without vertical links.

The group controls sit above the upper row. Horizontal groups retain their centered header behavior. Native fixtures check bidirectional vertical reflow and exact center-edge seam closure at multiple hinge angles.

## Accessibility rail and keyboard

Accessibility is always supplied as a separate Bracer rail item, outside the normal module ordering/count. With Framework expanded, rolling the wrist toward a handle-holding orientation reveals it. Either roll direction is supported and mirrored between hands. It shares the normal retract animation/origin when Framework closes, and turning between rails does not trigger automatic retraction. The module panel uses the selected rail's plane.

The rail offers Show Desktop Keyboard, Hide Keyboard, Backspace, Enter, Tab, Escape and arrow keys. SteamVR's minimal keyboard events are serialized to the existing PC portal session as keyboard keysyms; Unicode and special keys are supported. Events from both global and overlay queues are deduplicated by consuming character input only from the owning overlay queue. Desktop typing requires the keyboard permission granted by RemoteDesktop.SelectDevices; normal Framework text-field typing keeps its existing behavior. Old pointer-only restore tokens are deliberately renewed so the keyboard permission can be requested; subsequent tokens record their granted device types.

## Validation and deployment

A full isolated Python run passed 440 tests across 37 files. Additional resolution tests, final native/portal input tests and JavaScript UI tests were run after the final changes; final receipts are recorded below. Tests use fake OpenVR interfaces and portal sessions. No second live PC OpenVR client was created. No Steam/SteamVR process was stopped or restarted.

The build is installed atomically on the PC and activated as a separate checked release on the Frame, with the prior Frame release and configuration backup available for rollback. Only Framework services may be restarted during installation. The user loads the new PC helper through a normal SteamVR quit/start and approves desktop keyboard access when requested.

### Final receipts

- Full Python run: 440 tests / 37 files, zero failed files; four additional resolution/vertical-group tests passed (444 total).
- Final native monitor suite: all 32 passed, including keyboard portal delivery. The final cursor latency change additionally passed both desktop tests.
- Final JavaScript suite: all seven test files passed; Monitors resolution/vertical bend and Accessibility actions run in both Panel and Bracer views.
- `git diff --check` passed.
- PC installed helper SHA256: `661d84939053e951b3d35047de74487e304e280ccc31ccf143957715e94a1229`.
- Active Frame release: `/home/steamos/.local/share/framework/releases/v1.0.22-monitors-r21-20261119033918-998545`.
- Frame helper SHA256: `781fdaf9fc1f790784058ec9dd171d7f8cc0951b50da22281ad9e58bd41fdfc9`.
- Frame payload manifest SHA256: `7488af65d3d5599af41df440d1b39b85c9a02ad58cb322a28e9df1cba1e70993`.
- Previous Frame release: `/home/steamos/.local/share/framework/releases/v1.0.22-monitors-r20-20261119013048-975155`.
- Frame configuration backup: `/tmp/framework-monitors-r21-config-5xrc9pfr`.
- PC companion and GUI were restarted; Frame `framework.service` was restarted. Steam and SteamVR were not restarted.
- Automated fixtures verify software behavior; wrist presentation, OS keyboard interaction, resolution renegotiation and controller/physical mouse handoff still need acceptance testing in VR.

The final permission-upgrade fixture additionally verified renewal of an old pointer-only token, actual keyboard delivery, and subsequent grant restoration.
