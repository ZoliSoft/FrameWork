# Monitors revision 10 — placement crash and interaction update

## Crash evidence

The November 17, 17:22:27 PST crash is compositor PID 2175107, render thread
2175224. Its saved core is `/tmp/framework-vrcompositor-2175107.core`; the system
coredump is retained. Logs and GDB reports are preserved in
`/tmp/framework-monitors-r10-evidence` and `/tmp/framework-placement-*.txt`.

This differs from the earlier NVIDIA descriptor-write fault. The instruction at
compositor offset `0x42c370` dereferences RSI, which is zero. Its caller at
`0x185ffc` used the null result of texture creation without checking it before
requesting its shared handle. The parent texture request is **3440 × 1440**.
The compositor logged `CreateTexture - Unable to allocate memory` immediately
before the crash, followed by failed shared-image creation for that size.

The crashed session's monitor client log contains **308 Vulkan renderer
initializations**, including rapid alternation immediately before failure.
Revision 9 gave each monitor its own Vulkan device. Alternating submissions
therefore presented SteamVR's process-level bridge with a different device on
each monitor update. The repeated renderer initialization and resource exhaustion
are the identified trigger; Valve's internal resource-retention mechanism is not
fully symbolized. A later raw-upload fallback also hit the client's outstanding
shared-memory-block limit. The existing descriptor-pool workaround remains intact;
it does not fix this separate texture allocation failure.

## Patch

- All monitor render workers share one Vulkan device, queue, staging buffer and
  command stream, protected by a mutex. Each overlay keeps its own persistent
  image pair and texture descriptors. Mixed display sizes do not rebuild the device.
- Staging is bounded at 64 MiB, matching the existing maximum capture pixel count.
  Images remain allocated until after overlays are destroyed and OpenVR shuts down.
- A failed GPU upload pauses that monitor with an actionable error. Large desktop
  pictures no longer fall back to repeated `SetOverlayRaw` allocations. Small,
  infrequently painted grip icons still use raw uploads.
- The helper continues to hold its single OpenVR connection through failures.

The native regression driver now returns distinct devices if initialized twice
and rejects monitor submissions that change device. It rejects raw uploads of
desktop pictures. The suite exercises physical/virtual displays, differing sizes,
eight displays, hide/resume, Dashboard transitions, restore and Quit.

## Interactions and menus

- Unlocked monitors have **two side bend grips**. Hold either and pull toward you
  to increase curvature; push away to flatten. Release, lock, hide, tracking loss
  and recenter end the gesture. Curvature is persisted with placement.
- The top move handle holds the actual grab point. Controller yaw is corrected
  so pointing right turns the monitor face right. While holding the move handle,
  stick forward/back changes distance rapidly and left/right rotates the monitor.
  Those placement gestures suppress desktop input until released.
- Mouse motion uses the controller-tip ray's current intersection with the monitor
  surface, mapped through the actual flat/cylindrical geometry. It is refreshed
  every event tick, including before joystick scroll, rather than depending on
  filtered legacy mouse coordinates. Capture logical dimensions are retained.
  Status reports the injected pointer coordinates and dimensions for diagnostics.
- Monitors uses a compact monitor picker, one selected display's visibility/lock/
  width/curvature controls, and separate **Displays** and **Docking** tabs. Sliders
  use full rows so narrow Bracer layouts do not overlap their labels. Unavailable
  historical monitor slots are omitted from the active picker.
- **Settings → Buttons** reorders Panel and Bracer module buttons in both directions.
  Panel ordering is validated and saved in the shared configuration; Bracer order
  uses its existing persisted rail. Panel Settings remains reachable at the end.

## Validation and installation

- Python: **412 tests run successfully**, including 13 optional native skips.
- Screens native/integration suite: **25 tests passed** with fake Vulkan, OpenVR,
  portal and PipeWire services. No diagnostic OpenVR client was opened on the PC.
- JavaScript: **all 7 test files passed**. Tests include slider commits, compact
  docking, both reorder directions and the resulting rail order.
- Real Qt WebEngine previews at 640 and 350 pixels wide were inspected. Slider
  overlap discovered in the narrow preview was corrected; no horizontal overflow.
- Both native helpers build; source whitespace checks pass.

PC installed helper SHA-256:
`f70ab2227412eeb262d5dd3fe9141d06993b2c8ad250556fd0700532ab17d2e4`.
It matches the tested revision 10 candidate. The companion and GUI were reloaded.
The existing connected PC helper was preserved; **quit and start SteamVR normally
to load revision 10**. Do not kill and manually relaunch the helper.

Headset release:
`~/.local/share/framework/releases/v1.0.22-monitors-r10-20261118020110-678285`.
Payload checksums, architecture and service/RPC health were verified with automatic
rollback available. The new release and native interface are active. The Frame
native binary is unchanged from revision 9:
`67e003b78de74a228a30f383fd27c006a9b314d4cdd8ce28c31e073d615a5f25`.

Hardware acceptance remains: repeat the previous placement-crash scenario and
confirm stable renderer initialization/resource use, pointer alignment at screen
edges, both bend grips and depth/rotation direction in VR. Automated geometry and
lifetime tests do not substitute for that observation.
