# Monitors revision 16 — curved and grouped controls

## Findings and changes

Revision 15 was loaded during the latest report. Its live counters recorded
successful padlock/link events on the virtual monitor, with none on the physical
monitor. The failure depends on the surface/geometry rather than a completely
inactive button path.

The installed Steam Frame controller legacy binding maps Grip to analog axis 2
(`left_axis2_value1` / `right_axis2_value1`) as well as digital Grip actions.
Rotation previously checked only the digital bit. The helper now accepts that bit
and analog Grip, including the second axis component, with press/release hysteresis
matching the binding thresholds. Wrist movement without Grip still cannot turn a
monitor. Per-monitor `grip_frames` diagnostics expose detected Grip activity.

Top control rows now curve with their monitor/group. Button placement and direct
hit testing share that curvature and group transform. The row sits forward of the
picture; a minimum control radius keeps narrow monitors' controls readable. The
opaque header fill is removed. An explicit input mask supplies its clickable
regions without drawing a background card; the normal grip and icons remain.

Proximity snapping only aligns edges and does not change the link graph. Use the
chain or **Link Nearby Edges** to link explicitly. The chain's active color is tied
to existing links, rather than mere proximity. Existing saved links are retained.

A linked group has one top control row. Even groups place it at the center along
the group's arc; odd groups put it above the middle monitor. Its height clears the
tallest member and attached top content. Other group members' top rows are hidden
and excluded from input. The group row moves/locks the group, its chain unlinks the
whole group, and its × hides the group. Per-monitor menu actions remain available.
Moving between group ownership states releases stale header input cleanly.

Top-mounted Panel mouse input is mapped from the tracked ray's world-space hit on
the actual curved visible surface, then through the texture's crop into page pixels.
This covers the right side of a Panel rendered on a larger canvas. A missing source
controller index works with one visible hand; ambiguous two-hand hits preserve the
normal event path. The established Command Bar placement fixes remain unchanged.

## Verification

- Full Python regression run: 427 tests completed successfully, with 14 optional
  native skips.
- Full isolated native/capture run: all 30 tests passed. Final focused checks also
  passed for the missing-index input correction and one-header/two-header changes
  during link/unlink.
- All seven JavaScript test files passed.
- Controller checks cover analog axis-2 Grip with no digital bit, hysteresis,
  frozen orientation after release, curved group button hits, disabled non-owner
  rows, and transparent header pixels.
- Geometry checks cover explicit snapping without links, even/odd group centers,
  differently sized curved monitors, and matching button/rendered-header geometry.
- The actual Frame placement class checks pointer coordinates across the entire
  top Panel, including its rightmost controls, for flat/curved surfaces cropped
  from a 2048×1024 texture.
- In the real offscreen Qt Panel page, Playspace and Detach Command Bar buttons to
  the right of Room View dispatched their original mocked actions.
- Existing native tests continue to check one PC OpenVR connection, a shared Vulkan
  device, quit ordering, capture pause/resume and monitor lifecycle. No additional
  live PC OpenVR client was started.

## Build and load

The PC binary is installed atomically at
`~/.local/share/framework-pc/native/framework_screens`.
SHA-256: `c156f8c6f382b4f841d92421a058dfd296c53d6d9a5380eb864f3107e4cc9733`.
The connected revision 15 process is retained until **SteamVR quits and starts
normally**; it was healthy after the user's connection was restored.

The final headset payload manifest SHA-256 is
`859bfde87688b2ed92cc10f6d16882b3b724c242663c94eb193ed878e7be35c4`.
Active headset release:
`~/.local/share/framework/releases/v1.0.22-monitors-r16-20261118221115-941944`.
Native SHA-256:
`e10cd7abde0de3c9769e49e08a57d2790b5a7a74bc01c1ad6fbdbc3261201239`.
Activation verified hashes and monitor RPCs. The headset helper and both PC
services are active. Revision 15 is retained for rollback, with headset configuration
backup at `/tmp/framework-monitors-r16-config-n2f5_f4j`. The live PC helper remains
revision 15, PID 3811341, until normal SteamVR restart. Library/app consolidation is
preserved; alignment currently waits for a worn headset and visible controller.
In-headset acceptance remains necessary for Grip
feel, curved lock/link access, absence of the card, explicit linking, centered
group controls and all top-mounted Panel buttons.
