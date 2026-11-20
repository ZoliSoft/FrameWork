# Monitors revision 14 — linked screens and direct controls

## Interaction changes

The top padlock now has a physical ray/plane hit target independent of SteamVR's
overlay hit result. A fresh digital or analog trigger edge can activate it even
when no overlay mouse-down arrives. Explicit button taps no longer require the
laser dwell, while held-trigger sweep-over and duplicate events remain excluded.
The small control overlays now declare their actual bitmap mouse scales.

Moving a monitor uses the tracked wearer's position for yaw and pitch, preserving
manual orientation relative to that facing frame. Twisting or bending the wrist
adds deliberate rotation without requiring Grip. A small wrist dead zone filters
jitter. Stick depth and yaw remain available; Grip plus vertical stick trims tilt.
The grabbed point stays attached to the controller ray. Desktop pointer mapping
reconstructs the world hit from ray distance before evaluating flat/cylindrical UVs.

The two bend grips are exact horizontal mirrors. Controls use the selected theme's
inactive and accent colors, synchronized through the authenticated companion and a
separate theme file. The strict legacy `screens.json` format is unchanged.

Top and side attachment corridors reserve room for the move, lock, hide, link,
resize and bend controls. Top buttons stay on a readable flat control row even on
small, deeply curved monitors. A top-docked Panel and Bar stack rather than overlap.
Panel/Bar layer ordering puts them above monitor pictures and below the Bracer.
The Bar has an additional digital/analog trigger path using its own runtime's tip
ray, with raw release ownership and duplicate-event suppression. Its real browser
page and forwarded button action were also checked independently.

## Linking

Move an unlocked screen edge within 18 cm of a compatible neighboring edge. Its
chain control highlights; release the move grip to link, or click the chain.
The Monitors module also exposes **Link Nearby Edges** and **Unlink Monitor**.
Clicking an existing chain unlinks that monitor's edges.

Links form ordered chains with no branching or cycles. Linked monitors move,
rotate, scale and lock together. Bending either outside grip rebuilds the group
on one cylinder, using a common radius even when screen widths differ. The widest
member limits bending so every monitor remains within the supported monitor range.
Scaling respects each member's size limits. Internal bend/resize controls hide;
outside grips remain available. Side-docked Panels move to the group's outside
edge and continue its bend radius. Top attachments remain over their selected
monitor. Links are saved separately in `screens_links.json` using monitor IDs.

## Following and stopping capture

During a grab, geometry polling increases to about 30 Hz; idle polling remains
10 Hz and stopped sharing uses 4 Hz. The existing single in-flight request limit
prevents request/thread accumulation. Local tracking samples arrive every 33 ms.
Native attachments fill sample intervals with bounded prediction, limited to
40 ms, 8 cm and small orientation/scale changes. Prediction ends on release,
discontinuity or stale data. Existing freshness and runtime-origin checks remain.
Normal headset feel and cross-runtime latency still require acceptance in VR.

The **×** beside an unlocked monitor's padlock hides just that monitor and pauses
its capture node. Restore it through **Monitors → Visible** or **Show all monitors**.

**Stop Desktop Sharing** pauses every monitor's PipeWire capture node, desktop
input, texture uploads and laser ownership. **Resume Desktop Sharing** resumes
within the same VR connection. Docked utilities remain available while capture is
stopped so Resume is reachable; hidden monitors are excluded from new drop targets.
This stop lasts for the current VR session. A new normal SteamVR session resumes
the configured workspace. Vulkan images/device and portal sessions remain allocated
for the established crash-safe lifetime; stopping does not reclaim their memory
or terminate SteamVR/the headset's VR streaming connection.

## Verification

- Full Python regression run: 425 tests completed successfully, with 14 optional native skips.
- Complete isolated native/capture run: 28 tests passed, followed by final focused
  checks for capture pause/resume, linking and the actual Frame placement/Bar ray.
- All seven JavaScript test files passed, including Panel and Bracer controls for
  link/unlink and stop/resume.
- Native checks cover unequal-width curved seams at arbitrary tilt/roll, graph
  constraints, controller ownership, analog trigger hysteresis, missing padlock
  overlay hits/events, mirrored grip pixels, bounded follow and stale-data release.
- Capture checks confirm zero continuing submissions while stopped, both nodes
  pausing, successful same-process resume, saved layout preservation, linked
  curvature/scale/lock propagation and one OpenVR connection / Vulkan device.
- Wide and 350-pixel offscreen Monitors previews had no horizontal overflow.
- The detached Command Bar's real Qt browser page forwarded a physical test click
  and performed its original Panel action. No extra live OpenVR client was started.

## Installation

PC binary SHA-256:
`1323d56cffdaf5480263d7d110848110d9a501992ddaa9cb000401178694fa17`.
Installed atomically at `~/.local/share/framework-pc/native/framework_screens`.
Companion, GUI, geometry validator and menu sources match the workspace. The live
revision 13 helper, PID 3646286, was healthy and left connected; **quit SteamVR
normally and restart it to load revision 14**.

Active headset release:
`~/.local/share/framework/releases/v1.0.22-monitors-r14-20261118202409-919434`.
Native SHA-256:
`7b0a10a14d125c8686d2ff05df7bc839413f8729d7b49ffc6761da532a0bbfe7`.
Payload manifest SHA-256:
`d78ecd6f4e098412087344e7099df1dd8a4d5b92b4941862561cd4c1ca9a57f1`.
Activation verified every source hash and monitor RPCs, and both PC services and
the headset service are active. Configuration rollback is retained at
`/tmp/framework-monitors-r14-config-jul2pe_b` on the Frame, with revision 13 retained
as the previous release. The live check confirmed the headset library remains
selected and PC Desktop/PC Library remain consolidated. Alignment currently waits
for a worn headset and visible controller. Headset acceptance must include padlocks, wrist yaw/pitch, Bar buttons,
linked edges, Panel curvature/follow, per-monitor hide and stop/resume during games.
The virtual keyboard and new accessibility wheel remain deferred for discussion.
