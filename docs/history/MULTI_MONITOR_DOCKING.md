# Framework monitor docking

The Panel and Command Bar can attach to a selected monitor through the standalone
**Monitors** module in the Panel or Bracer. The persisted configuration contains
only stable monitor IDs, Panel side and Command Bar position. Panel and Command
Bar targets are independent; older single-target layouts remain valid. OpenVR handles,
PipeWire node IDs and coordinate transforms are never persisted.

## Runtime boundary

Monitor overlays run on the PC; the Panel and Command Bar run on the Frame.
Their standing spaces may have different origins and rotations. Remote overlay
handles are never appended to the Frame's local Steam-window target list.

The PC helper publishes monitor geometry and HMD/controller tracking through its
existing private status socket, using its existing OpenVR connection. The authenticated
companion `/screens/docking` endpoint validates the snapshot. The Frame service polls
it while Monitors is enabled and the PC is paired (or an attachment is selected),
and collects tracking from its existing native helper. This supplies drag targets
before the first menu attachment.

`RuntimeAlignment` calculates a rigid transform from the two HMD poses and checks
shared controller positions within 6 cm. Calibration requires three stable samples,
a still head in both runtimes and consistent transforms. Once calibrated, controller
motion does not disturb the mapping; HMD consistency continues to check its validity.
Runtime session IDs and recenter revisions identify each origin. A change invalidates
the mapping and requires calibration again. The generic geometry RPC continues to
report `frame_attachment_ready: false`: a PC snapshot alone cannot grant attachment.

Only fresh local/remote tracking and timely network responses are accepted. The
native target is bound to the Frame helper's own session/revision and expires after
750 ms. Hidden/missing targets, errors and stale updates hide the docked surfaces.
No identity mapping is assumed. Calibration uncertainty is shown in Monitors.

Revision 14 keeps already-docked utilities available when **Stop Desktop Sharing**
pauses capture, so **Resume Desktop Sharing** remains reachable. These retained
anchors still require current tracking and valid origin mapping; paused monitor
pictures are excluded from new drop candidates. Individually hidden monitors
continue to follow the normal visibility rules.

## Geometry and behavior

Each snapshot records schema version, sample sequence, runtime identity/revision,
logical monitor ID, overlay key, kind, visibility, pixel and physical dimensions,
curvature and a right-handed orthonormal 3x4 pose. Invalid data fails closed.

The native helper calculates the rendered left/right edge and tangent of the actual
monitor cylinder. The Panel reuses its existing curved-window layout, continuing the
same radius past the configured gap. The Command Bar reuses the existing above-window
positions: left, center, right and across, or stays on the Panel. Flat monitors use
the corresponding flat edge. Movement, tilt, resize and curvature changes carry the
attachments together. Repeated identical geometry does not force a relayout.

Linked monitor chains share a bend radius. Side attachments use the group's outside
edge, and their own curvature continues that radius. Reserved top/side corridors
keep monitor controls clear. During movement the geometry channel updates at about
30 Hz, with short bounded prediction in the native helper between samples.

Drag the Panel to either rendered side edge or above the left, center or right,
and release when the placement outline appears. The Command Bar uses the top
positions. The same candidate search handles monitors and local Steam windows. Dragging away
releases that component in place and preserves the other component's attachment.
Menu undocking also leaves the Panel in place. Existing Panel Settings commands
update the same monitor selection. The menu exposes direct side/alignment buttons;
fine monitor size, curvature and tilt controls are collapsed by default.

Candidates use the same calibrated, session-bound geometry as selected targets.
Steam candidates are measured independently of the Panel target, allowing either
component to return to Steam while the other stays on a monitor. Controller release
finalizes the drop even without a local overlay mouse-up. A recenter clears the
native candidate list immediately. A drop persists only a
validated monitor ID and alignment; it never accepts a client-supplied pose.

## Verification

Tests cover geometry validation, flat/curved edges on both sides, rotated monitor
poses, rigid origin mapping, stale/mismatched origins, controller disagreement,
recenter and session changes, backend docking RPC/watch behavior and Panel/Bracer UI.
Native fake-runtime checks cover independent monitor lifecycle and one held OpenVR
connection. Both helpers build. Actual cross-runtime visual alignment, curved hit
mapping and steady-state performance still require headset acceptance.
