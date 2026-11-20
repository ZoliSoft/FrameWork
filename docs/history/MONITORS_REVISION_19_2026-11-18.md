# Monitors revision 19 — read Grip independently of Trigger

The user confirmed the side Grip is the intended rotation modifier. The live
revision 17 helper still recorded zero Grip frames after many additional move
events, with the revision 18 binding selected successfully.

## Reproduced software failure

`ScreensInput` samples Grip and squeeze independently, but its legacy-shaped
`read()` result is valid only when a Trigger action is available. `ScreensArrange`
used that result as a prerequisite for reading **Grip** too. A valid Grip sample
could therefore be discarded when the Trigger action was unavailable, despite
overlay mouse events continuing to own the monitor drag.

An isolated controller regression now makes Trigger unavailable while holding
Grip and moving the grabbed controller. Before the patch, the monitor kept its
orientation and the assertion failed. The patched arrangement reads the rotation
modifier directly from the matching hand's action snapshot, independently of
Trigger availability, while still requiring valid tracked controller poses.
The same regression now passes: wrist motion rotates the monitor, releasing Grip
freezes orientation, and the overlay's mouse-up ends the grab. The desktop pointer
and its Trigger release logic retain their existing behavior.

This establishes and fixes a software defect. It does **not** prove that this is
the only cause of the user's hardware failure: no held-Grip sample was captured
from the actual headset during this turn. The change requires in-headset
confirmation after the PC executable is loaded.

## Capture and verification

Temporary readers compared the PC's physical input-debugger feed, the headset's
physical feed and the current helper's private status socket. The completed
five-minute captures contained resting input only; no physical Grip press was
recorded. Both physical-feed subscriptions were cancelled automatically and all
readers exited. They created no OpenVR clients or injected input.

Local capture files:
`/tmp/framework-r19-raw-input.jsonl` and
`/tmp/framework-r19-helper-input.jsonl`.
Headset capture: `/tmp/framework-r19-raw-input.jsonl` on Frame.

The new controller regression failed before and passed after the patch. The
complete opt-in monitor regression suite passed all 32 tests in 92.6 seconds,
including isolated OpenVR/capture lifecycle fixtures and the real Bar page cycle.
`git diff --check` passed. Python and JavaScript sources were not changed in this
revision.

## Installation

Revision 19 is installed atomically at
`~/.local/share/framework-pc/native/framework_screens`.
SHA-256:
`a7976deb2f63295b9285724cd93f7a63d0f4a72620de8d01a95f1b2970218103`.
Installed files and bindings were verified. The existing revision 18 binding is
retained; this revision changes the code consuming its Grip state.

At installation the live helper remained revision 17, PID 4053027, healthy and
capturing. **Quit SteamVR normally and start it again to load revision 19.**
Neither SteamVR nor its live helper was restarted or terminated by the update.
The headset stays on revision 18, including the previous Command Bar fixes; it
does not need another FrameWork service restart for this PC-only change.
