# Monitors revision 15 — direct buttons, placement and outside controls

## Changes

Revision 14 was loaded during the latest report. Its live per-monitor counters
still showed zero padlock activations, while placement and desktop input worked.
Lock/link/hide icons now use the same broad input surface as the working top grip.
The icons themselves accept no input and are excluded from laser activation; the
header dispatches clicks by button region. Mouse-downs lacking coordinates can use
a recent header mouse position. A locked monitor retains this input surface, so
its padlock remains usable. Existing raw trigger fallback remains available.
Diagnostics now include header moves/clicks, link clicks and external UI extents.
This replaces the separate icon input path; headset acceptance is still required.

**Trigger + top grip moves; Grip permits rotation.** Wrist movement and head
position cannot change yaw, pitch or roll without Grip. Releasing Grip freezes
the chosen orientation, and pressing it again uses only the latest wrist delta.
Physical hand push/pull has 3× depth response, while lateral/vertical placement
retains its ordinary response. Stick push/pull has a smaller dead zone and faster
distance adjustment. Overlay scroll events also adjust distance when legacy
joystick axes are unavailable. Grip + horizontal stick still turns the monitor.

The Command Bar had two concrete placement failure paths: an active drag retained
its monitor binding until release, allowing the 750 ms freshness limit to hide it;
and undocking changed between its dedicated page and a band of the Panel page.
A drag now releases the dock immediately and keeps the same dedicated page/surface.
Free Bars remain drawable when their previous monitor/window is unavailable.
Returning from Steam also clears the top dock index; previously a free Bar could
continue following the Panel's window. Reopening the Panel no longer overwrites an
already placed detached Bar with its clamped gaze-relative save. Returning a Bar to
the Panel remembers its world position for subsequent free detachment.

Updated monitor attachments use the configured ordinary gaps (3 cm by default),
without reserving space between the monitor and the Panel/Bar for monitor handles.
Instead, the Frame reports the actual attachment widths/heights, and the PC moves
the monitor's top controls above attached top content and its side/corner handles
beyond side-attached Panels. Both rendering and direct hit tests use this same
geometry, continuing the screen's cylinder. No additional graphics device or live
OpenVR connection is opened.

Attachment extents use the existing bounded polling channel: its request becomes
an authenticated POST that returns the same status snapshot. The private helper
socket validates the current runtime session and recenter revision. Extents expire
after 750 ms and are cleared on recenter. Older helpers retain the revision 14
spacing until the updated PC helper loads. Explicit unlink also suppresses automatic
re-linking at the same touching edge until the monitors separate.

## Verification

- Full Python suite: 427 tests completed successfully, with 14 optional native skips.
- Full isolated native/capture suite: all 30 tests passed. The final input-surface
  change also passed the full-process Dashboard/header lock check.
- All seven JavaScript test files passed.
- Controller checks cover shared-header padlocks on locked monitors, link clicks
  with missing source/down coordinates, no movement initiated by button clicks,
  Grip-only rotation, frozen orientation after release, depth gain and scroll-based
  push/pull without a legacy joystick.
- The real Frame placement implementation checks monitor/Steam drag detachment,
  retained world pose, continued availability after losing old dock geometry,
  and continued use of the dedicated Bar page.
- Geometry checks cover controls outside flat/curved, tilted/rolled attachments;
  stale extents, malformed requests and mismatched runtime origins are rejected.
- Capture lifecycle checks activate the padlock through the header, persist its
  setting, accept/clear attachment extents, reject a changed origin, and retain
  the established single-connection/shared-Vulkan lifetime.
- The actual detached Qt Bar page forwarded a button click in free placement.

## Build and load

PC binary SHA-256:
`916de1a0199db55dc62dad2e05782d086ceddf438410b020caf6ed3b66bf88c7`.
The installed helper is replaced atomically. The live revision 14 process is left
connected; **quit SteamVR normally and restart it to load revision 15**.

Active headset release:
`~/.local/share/framework/releases/v1.0.22-monitors-r15-20261118210859-928364`.
Native SHA-256:
`06ea33e3121dc61eebbf161affa8f6f20c2f0509d2bd8552fcbbe7be7e800796`.
Payload manifest SHA-256:
`2ccdcc7837fa4a7f702cf67fdab46eb9b662382ac4cf4b78ca2bbf01a69182e3`.
Activation validates source/binary hashes and retains previous-release and
configuration rollback. Activation succeeded; Framework and both PC services are
active, and the running headset helper matches the recorded binary hash. The
previous revision 14 release is retained, with configuration backup at
`/tmp/framework-monitors-r15-config-ew1kpsb_` on the Frame. The PC helper remains
revision 14, PID 3753724, until a normal SteamVR restart. Live verification also
confirmed the headset library default and PC Apps consolidation. Alignment waits
for a worn headset and visible controller. After loading both sides, retest lock/unlock, link/unlink,
long Bar drags between systems and free space, placement without Grip, rotation
with Grip, and the handle positions around side/top attachments.
