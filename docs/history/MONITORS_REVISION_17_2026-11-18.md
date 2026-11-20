# Monitors revision 17 — controller actions and Dashboard return

The loaded revision 16 helper recorded thousands of monitor drag events but zero
Grip frames on both monitors. Reading more legacy analog components had not
resolved the missing modifier. The new helper uses an explicit SteamVR action
manifest and bindings, initialized on its existing connection before event polling.
Arrangement, desktop button release, and stick scrolling share one action snapshot
per tick. They do not mix action input with the legacy controller API, which is
disabled once an action manifest is selected. Legacy input remains available when
no manifest is installed; a partial action initialization never silently switches
back to that disabled API.

Bindings cover Steam Frame, Touch, Index, Vive and Windows Mixed Reality controllers.
Trigger grabs/clicks, Grip enables wrist rotation, and the stick controls depth or
desktop scrolling. Frame's upper bumper is also a rotation modifier, on a separate
action from Trigger. Both modifiers are supported because the user's term “grab
button” could refer to either. Controller diagnostics now report action mode,
errors, active hands, squeeze, Grip and bumper state. Actual headset confirmation
of the new input path is still required after normal SteamVR restart.

The visible grip is reduced from roughly 15 cm to 7.5 cm wide and about 1 cm high.
Its transparent texture increases from 256×32 to 1024×128. Mouse scale, intersection
mask and button routing use those same dimensions; broad button hit regions are
retained. No background card is introduced.

The Steam UI FrameWork button now sends an explicit Dashboard summon request. A
Panel assigned to a monitor, including a hidden monitor, returns beside the visible
Steam window. Its monitor selection is cleared through the existing persisted dock
protocol. A Panel already beside that window retains normal open/close behavior.
Ordinary scene toggles keep their original semantics. The hidden-window/taskbar
return also clears stale monitor binding, and return branches acknowledge the menu
state immediately. Independent Command Bar placement is retained.

Implementation follows Valve's [SteamVR Input documentation](https://github.com/ValveSoftware/openvr/wiki/SteamVR-Input)
and [action manifest documentation](https://github.com/ValveSoftware/openvr/wiki/Action-manifest).

## Verification

- Full Python suite: 429 tests, 14 optional native skips, successful on the
  diagnostic rerun. The first invocation exited with signal 11 without a traceback;
  the complete rerun with verbose names and Python fault handling passed in 23.6 s.
  Its log is `/tmp/framework-monitors-r17-python-tests.log`.
- Isolated native/capture suite: all 31 tests passed in 91 s, with a fake OpenVR
  library. No additional live OpenVR client was started.
- All seven JavaScript test files passed. `git diff --check` passed.
- Controller regression checks exercise action-driven Grip rotation, frozen
  orientation without Grip, separate bumper/Trigger state, stick scrolling, desktop
  release on input loss, and zero legacy reads when actions are selected.
- Actual Frame placement code checks Dashboard return from a hidden monitor,
  persisted dock clearing, return from free placement, and subsequent toggle
  behavior. Existing docking, curved input, link/group and capture checks passed.
- Installation verifies every binding file and preserves the live helper inode.

## Installation

PC binary: `~/.local/share/framework-pc/native/framework_screens`.
SHA-256: `89551377d9ee48cbbc192b65c781ae35efcbf0791291d7db717bd6c0a398c62f`.
Bindings: `native/input-r17/`, installed before the matching binary.
The connected revision 16 helper, PID 3926860, remains healthy and paused with its
existing hidden-monitor settings. Revision 17 loads after a normal SteamVR quit
and start. SteamVR was not stopped or restarted by the update.

Active Frame release:
`~/.local/share/framework/releases/v1.0.22-monitors-r17-20261118225216-948809`.
Native SHA-256:
`d4f9934df9eeaf8c5638a0206009249ff5c82daba07323132f5c349dd387c9d3`.
Payload manifest SHA-256:
`1b06a14ca2662a5912c5e5063908121deb89f5358d890cab2e58b2b67feaff3c`.
Activation verified checksums and monitor RPCs. Revision 16 remains available for
rollback; the headset configuration backup is
`/tmp/framework-monitors-r17-config-i_zqz09q`. Both PC companion services are active.

In-headset acceptance: check the compact grip; Trigger plus Grip (or Frame bumper)
for yaw/pitch/roll; release the modifier to place without rotating; and click the
Steam UI FrameWork button with the Panel left on a monitor or hidden monitor.
