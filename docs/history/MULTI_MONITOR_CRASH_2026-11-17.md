# Screens crashes — November 17

**Investigation update:** both NVIDIA compositor cores now confirm a full
200-slot descriptor pool followed by ten writes to a null descriptor set. See
[the direct core evidence and root-cause analysis](MULTI_MONITOR_DESCRIPTOR_CRASH_2026-11-17.md).
The earlier hypotheses below are retained as the investigation history.

The user reported SteamVR crashing when locking a monitor, the laser not working on
monitors, and dark boxes behind the move/resize/lock handles (helper revision 5).
Logs and core-dump metadata were preserved in
`/tmp/framework-screens-crash-20261117-1013` on the PC.

## What the logs show

| Time | Process | Event |
|---|---|---|
| 08:45:55, 10:09:33, 10:10:19, 10:13:23 | framework_screens | SIGABRT on **every** SteamVR quit |
| 10:10:06–07 | vrcompositor | `VkResult is "UNKNOWN_ERROR"` (`vulkanrenderer.cpp:3719`), then SIGSEGV in `libnvidia-glcore`, 6 s after start |
| 10:11:59 | vrcompositor | `Vulkan transfer ring buffer overflow; transfer size 2315040!` (same as November 16) |

**Helper abort at quit (a FrameWork bug, fixed).** The return address is the
`IVROverlay::DestroyOverlay` call in the helper's final cleanup, aborting inside the
Vulkan loader. Each monitor's render thread destroyed its own Vulkan device when it
ended; SteamVR's client still held its copy of that monitor's last image on that
device, and freed it during `DestroyOverlay`. The compositor log confirms the
helper's overlays were only removed "because that process disconnected".

**Ring-buffer assertion (SteamVR bug, trigger reduced).** In the 50 s before it, the
compositor logged `Restoring system laser mouse` / `Resetting system panel interaction
mode to Gamepad on system focus loss` about 20 times; the assertion came 42 ms after
one. Those are the handles taking and releasing SteamVR's laser each time a ray
crossed one: three per-handle gates with a 250 ms grace. [SteamVR-for-Linux
#1006](https://github.com/ValveSoftware/SteamVR-for-Linux/issues/1006) traces this
exact size to the compositor's "Tile Floor" mesh (about 2.3 MB of vertices) rebuilt
through a ring-buffer path that does not wrap; dashboard and laser-pointer changes
rebuild it. Users report `dashboard.enableLTCReflections: false` in
`steamvr.vrsettings` (no floor reflections) as the workaround. It was unset (default)
on this PC. **Tweaks → Streaming → SteamVR on the PC → Disable floor reflections** now
sets it (PC setting `floor_reflections`); at the user's request it was also set directly
while SteamVR was closed, with the original file kept as
`steamvr.vrsettings.framework-backup-20261117`.

**Compositor Vulkan error at start (cause not established).** It came 6 s after the
helper connected and 2 s after its first textures. No GPU Xid was logged. At that
time up to three render threads called SteamVR's client (`SetOverlayTexture`, each
with its own Vulkan device) concurrently with the event loop, and the client's log
shows several of its per-device renderers initializing at the same moment. That
concurrency is removed; whether it caused this crash is not proven.

## Revision 6

- Teardown: overlays are destroyed, then `VR_Shutdown`, then the Vulkan devices. Each
  monitor owns its uploader; render threads no longer release it.
- One lock serializes every OpenVR call (event loop, settings, render threads'
  `SetOverlayTexture`/`SetOverlayRaw`/Vulkan setup). Frame copies and GPU waits stay
  outside it.
- One laser gate for every monitor and handle (the Frame panel's `LaserGate`
  pattern): surfaces always accept laser mouse input; the
  `MakeOverlaysInteractiveIfVisible` flag is set on all visible ones together after
  100 ms of aim, held while pressed/dragging and for 600 ms after. Moving between a
  picture, its handles and other monitors changes nothing in SteamVR. The status
  reports `laser_mode_changes` so the rate can be checked in the headset.
- The monitor picture is now a laser target (the laser shows on it). Clicks on the
  desktop are still not sent (M4); the picture never moves the monitor.
- Handles: transparent, anti-aliased marks with a dark rim (grip pill, three-stroke
  corner, padlock open/closed), painted once; hover/held colour by `SetOverlayColor`
  (Panel grey, FrameWork accent) instead of texture uploads.

Automated: native lifecycle tests now assert every overlay is destroyed before
shutdown and input is released before the Quit acknowledgement; the gate tests cover
dwell, hold, no-change movement between surfaces, hidden handles and refused flags.
Not proven without the headset: that the compositor crashes stop.

## Later crashes (12:10–12:11): still open

A newer capture, `/tmp/framework-screens-crash-20261117-b`, was preserved after
the revision 6 changes. It contains two distinct failures:

- At 12:10:33, `vrcompositor` again reported `UNKNOWN_ERROR` at
  `vulkanrenderer.cpp:3719` and took SIGSEGV in `libnvidia-glcore.so.620.70.06`.
  This is not the floor-mesh ring-buffer assertion. Serializing OpenVR calls and
  disabling floor reflections have not established a fix for this failure.
- At 12:11:47, Screens itself took SIGSEGV in `vrclient.so`, called from
  `ScreensUploader::upload`. Immediately beforehand its client log reports
  failure to allocate a shared compositor image. The server records Screens
  disconnecting and VR Link destroying swap textures at 12:11:48, after both
  failures. The helper's disconnect therefore did not precede this compositor
  crash. The underlying cause of the first crash is still unknown.

## Revision 7 candidate: late submissions during Quit

Review found a separate reproducible shutdown race. The event loop acknowledges
Quit while the render workers may still be waiting for a GPU copy. A worker could
then acquire the shared OpenVR lock and submit its completed texture after the
acknowledgement. The raw fallback and first Vulkan initialization had the same
missing quit check.

Revision 7 checks the shared quit flag under the OpenVR lock before each of those
calls. A copy already in flight can finish, but its texture is discarded; it
cannot fall through to a raw submission. Vulkan resources retain revision 6's
overlay-before-device teardown order.

The new `screens_texture_test.cpp` exercises the actual uploader with fake Vulkan
entry points and OpenVR interfaces. It verifies successful Vulkan submission,
persistent descriptors, and Quit arriving while a GPU copy is blocked, without
using a GPU or connecting to SteamVR. The previous native lifecycle integration
tests deliberately return no compositor interface and exercise raw uploads.

This fixes the demonstrated Quit race, not the unexplained 12:10 compositor
failure or every possible submission after a compositor failure without Quit.
The candidate was built/tested locally and subsequently installed at the user's
request. Headset acceptance remains open. See
[the review and continuation notes](CODEX_REVIEW_2026-11-17.md) and
[installation receipt and compositor diagnosis](MULTI_MONITOR_DESCRIPTOR_CRASH_2026-11-17.md).
