# Bracer orientation, cross-rail input, panel sizing and keyboard

## Findings

The Frame was running `v1.0.22-bracer-flare-slots-20261119-205818`, so this
report exercised the updated bracer runtime. The right bracer had no Framework
launcher, while both retract-on-look-away and a ten-second idle retract were
enabled. Its mandatory expanded state fought auto-retract, producing repeated
retraction logs. That could prevent the rail animation reaching the fully
expanded state required for editing.

Button artwork also used an automatic head-relative sign that could flip when
the bracer opened. Native bracer HTML inherited the main panel's fractional
width used for detached Command Bar layouts. Laser drops used the previous
frame's landing and could accept an unrelated controller release; the model-tip
lookup unnecessarily required `tip` to appear in the component enumeration.

## Changes

- **Buttons → Placement** has **All Button Rotation** and **Selected Button
  Rotation** controls, saved independently for each arm. They rotate artwork
  without changing slots, body fit, panel orientation or the expansion axis.
  Automatic head-relative flipping is removed.
- The cuff's longitudinal axis points toward the controller's back/elbow.
  Module buttons animate from the wrist toward their assigned slots, regardless
  of Framework icon rotation. Touch targets become active after the animation.
- Bracers without a launcher remain expanded. Automatic retraction is also
  suspended during editing and carrying. Saved retract preferences are retained.
- Omitted laser source indices resolve to the opposite controller. A held drag
  retains that controller through facet transitions, rejects the other hand's
  release and computes the landing from the release pose. Fresh physical trigger
  state is used when available. Rail/theme refreshes preserve the grabbed page.
- Controller-model tip lookup now matches the laser gate's direct component
  query. Editing rays originating inside the transparent cuff can land on an
  outward face. Both arms use the same slot and collision rules.
- Each native bracer page fills its own viewport. Its settings requests are
  scoped to the originating arm unless another arm is explicitly selected.
  Resize/zoom/module changes wait for a matching, epoch-tagged viewport report
  after layout; uploads apply the physical panel's texel aspect explicitly.
- The rail's **Keyboard** button opens SteamVR's native keyboard directly and
  leaves the current module unchanged. Opening it does not require a PC capture
  status lookup. Desktop typing continues through the existing authorized
  companion input bridge when available. Keyboard events are handled while the
  main panel is closed, and a global close waits for queued final characters.

## Validation

- Python suite: 482 tests ran successfully, with 22 optional skips.
- All seven JavaScript suites passed, including per-arm rotation/persistence,
  right-arm cross-rail GUI drops, viewport reports and keyboard field handling.
- Native bracer fixture drives actual pickup/carry/release handlers on both
  arms, omitted device indices, cross-facet release, wrong-hand rejection, touch
  drops, reordered rails, no-launcher retraction, direct keyboard dispatch,
  head-flip stability and artwork-independent expansion/panel geometry.
- Geometry tests cover laser entry and exit from inside tapered cuffs.
- Real offscreen native HTML rendered all nine modules on both arms at two
  viewport/zoom combinations: 36 layouts filled their own viewport and reported
  matching resize acknowledgements.
- Companion UI was rendered at 1400×920 and 880×740, with no page overflow;
  the rotation controls and preview artwork were visually inspected.
- Native source was compiled on the Frame. Installation retains saved fit,
  slot, size and retract values; the monitor helper is unchanged.

The PC UI and installation bundle are updated. The selected native release is
`v1.0.22-bracer-orientation-20261119-215443`, with source/binary hashes verified.
The native replacement is staged
for normal Frame SteamVR exit or next boot; the active VR overlay is preserved.
Hardware acceptance remains necessary after activation.
