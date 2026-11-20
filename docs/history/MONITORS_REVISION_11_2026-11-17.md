# Monitors revision 11 — locking, independent movement and reclining

## Changes

- The floating padlock accepts a one-shot overlay click without requiring a
  tracked controller identity or a raw trigger bit. Missing identities remain
  disallowed for controller-owned move/resize/bend gestures. Padlock clicks are
  debounced. The Monitors menu also uses acknowledged settings for its lock
  switch, preventing an older helper status sample from flipping it back.
- Moving with the top handle preserves the monitor's orientation. A controller's
  aim/yaw no longer automatically turns the monitor while moving it sideways.
- Keep the trigger held on the top handle and squeeze **Grip** to rotate and tilt.
  Controller rotation then changes yaw/pitch/roll. Releasing Grip freezes that
  orientation again. The stick adjusts distance/turn while moving, or tilt/turn
  while Grip is held. The **Tilt** slider allows precise up/down adjustment.
- Pitch and roll are validated, saved and restored. Ceiling-facing monitors are
  supported. Rendering, curved pointer coordinates, resize anchors, handles and
  docking snapshots all use the same complete 3D transform. Old zero-angle
  layouts retain their original pose. Commands requiring orientation support
  are rejected while an older helper is connected; zero defaults are omitted
  from writes to remain compatible during installation.
- Monitor pictures no longer hide or pause capture when Dashboard visibility
  changes. They opt into `VisibleInDashboard`; explicit Show/Hide still works.
  Handles and desktop input continue to release while the Dashboard owns input.
  This removes the picture-hiding rule affecting passthrough transitions. Actual
  passthrough composition still requires headset confirmation.
- Either bend grip measures pull/push toward the wearer's tracked head instead
  of assuming a world-forward direction. Sensitivity is 3.5 curvature units per
  metre of projected hand movement (about 10 cm for the full 0–35% range).
  Incremental clamping makes a push flatten immediately, even after pulling
  beyond maximum bend; there is no accumulated over-travel to undo.

## Verification

- Full Python suite: **413 tests successful**, with 13 optional native skips.
- Separate monitor native/integration suite: **26 tests passed**.
- All **7 JavaScript test files passed**.
- Tests cover missing-index padlock taps and persisted lock state, stale UI lock
  samples, independent translation/rotation, Grip tilt, ceiling orientation,
  rotated curved pointer coordinates, tilted resize anchors, bend direction and
  saturation reversal, capture staying active through Dashboard transitions,
  orientation save/restore, and compatibility with the running older helper.
- Native helper builds and source whitespace checks pass. Test VR, Vulkan,
  portal and PipeWire services are isolated; no extra live PC OpenVR client opens.

## Installation

PC helper revision 11 is installed at
`~/.local/share/framework-pc/native/framework_screens`. Its bytes match the tested
candidate, SHA-256:
`3e71ec303192ea0472c08539939319aa7f59ec24babc465d32c01f8b5c5c0b4d`.
The companion and GUI were reloaded. The connected PC helper is preserved until
**SteamVR quits and starts normally**; do not kill/relaunch it independently.

The headset is running
`~/.local/share/framework/releases/v1.0.22-monitors-r11-20261118050140-717167`.
Payload checksums and service/RPC health were checked, with rollback available.
Its native Frame binary is unchanged; the headset update carries menu behavior,
the Tilt control and gesture instructions. The previous release remains available.

After the normal PC SteamVR restart, retest quick padlock taps, sideways movement
without rotation, Grip rotation and overhead placement, passthrough visibility,
and pulling/pushing both bend grips.
