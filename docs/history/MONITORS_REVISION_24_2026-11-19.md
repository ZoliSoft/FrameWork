# Monitors revision 24 — responsive lateral and vertical placement

The user reported that pushing and pulling monitors felt responsive, while moving them up, down, left or right required excessive hand travel. The existing drag multiplied only movement along the initial grab ray by 4–10. Motion perpendicular to that ray remained 1:1.

The drag now amplifies that perpendicular motion by a gain fixed when the grab starts: `clamp(1 + 2 × reach_metres, 2, 6)`. At a 1.5 m reach, a 10 cm sideways/upward hand movement moves the monitor approximately 40 cm; at 2 m, it moves approximately 50 cm. Shorter reaches have a lower gain for finer placement. Forward/back gain, depth limits, joystick behavior and Grip-only rotation retain their existing behavior.

The initial grab direction defines the movement plane, so the same response works for monitors in front, to the side or overhead. Gains do not grow during a drag. Movement uses controller-position deltas rather than wrist aim, and remains independent of frame count. Existing range clamps resynchronize the grab anchor, allowing a small reverse gesture to move away from a limit immediately. Linked groups continue using their existing shared movement path.

## Validation

New movement regressions failed against the previous implementation, then passed with the patch. They cover all four perpendicular directions, diagonal mixed-depth grabs, immediate reversal and world-range limits. Existing tests cover identical motion in 1, 10 and 60 updates, wrist-angle independence, unchanged forward/back response, Grip rotation and frozen orientation after Grip release. The two-hand OpenVR fixture's previous 1:1 expectations were updated for the new 4x movement at its fixed 1.5 m hit distance.

The complete final monitor suite passed all 38 tests in 112.713 seconds. Native compilation and `git diff --check` passed. The final native helper reports revision 24. Validation uses fake OpenVR/PipeWire/Vulkan interfaces and creates no additional live runtime client. Physical feel remains an in-headset acceptance check after loading the updated helper.

## Installation

The tested helper is staged atomically at `~/.local/share/framework-pc/native/framework_screens`. The previous binary is retained at `/tmp/framework_screens_before_movement_20261119`. The deployment receipt is `/tmp/framework-movement-installed-20261119.json`; it records the installed hash, running PID, revision and configuration preservation.

Exit PC SteamVR normally and start it again to load revision 24. The connected helper and active VR session are retained during installation. This change needs no Frame-side update or PC GUI/service restart.

Installed SHA256: `ac26a68f1218b3b460d02148b390ee4e2e8d2c5a8fdde999cda23de12199a550`. The live helper retained PID `1333623`, remained on revision 23 and continued capturing. Saved monitor configuration was byte-for-byte unchanged.
