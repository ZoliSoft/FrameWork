# Monitor Grip recovery — November 19, 2026

The user reported that holding the controller's side Grip while carrying an unlocked monitor no longer rotated it. The live PC helper was revision 23 with the new rate-budget code. Monitor 0 was unlocked, arrangement was enabled, and both hands reported valid action bindings. Physical headset Grip was unavailable in the PC relay. No bindings, monitor layouts, capture caps or native rotation math were changed in this fix.

## Reproduced recovery defects

The Frame input reader could remain connected indefinitely after the input-server mailbox stopped delivering states: only a closed socket triggered reconnection. Separately, tracking loss correctly erased cached controller state, but reacquiring tracking did not request a full physical state. Subsequent capsense-only messages could keep the feed live while Grip remained unknown, until the user changed the Grip component again.

The reader now monitors subscription health every 500 ms while keeping a single websocket receive pending. A two-second silent feed or missing state for a tracked role closes and recreates the subscription, with a one-second retry delay. Clean websocket EOF also reconnects. Reconnection asks SteamVR for a full state for both hands. The existing 500 ms input lease, per-hand ownership, release behavior and pose checks still apply. Capsense cannot activate rotation. Status now distinguishes a connected socket from a live feed and reports the last-message age.

Keeping a single pending receive matters: repeatedly cancelling a websocket read at a timeout could interrupt a frame halfway through. Cancellation/disable closes the subscription and collects the pending read cleanly.

## Verification

- All 15 controller-input tests pass, including new silent-mailbox, clean-EOF, tracking-loss/held-state and healthy-feed regressions.
- Full Python suite: 474 tests, zero failures; 20 optional checks skipped in that run.
- A temporary read-only subscription using the patched module connected to the real Frame input server, received known state, cleared cached state to model tracking loss, and automatically recovered a fresh known state in **3.123 seconds**. It closed on completion. This verifies physical-feed recovery, not a user-performed rotation gesture.
- The live subscription was refreshed by briefly cycling only Frame Monitors integration and restoring its enabled setting. SteamVR, the native overlay and PC monitor helper were not restarted. With the headset off/untracked during the diagnostic window, the existing application still reported unknown tracked input. The bounded PC recording contained resting input; no physical Grip reproduction was captured.
- The isolated native controller fixture also passed, covering Grip-only rotation, release/freeze behavior, physical relay input and expiry.
- `git diff --check` passed. Deployed module SHA256: `ab918b563ccbbaddd2c766f77845bbfb70031b0c7c3637f0e550a163311c22ee`.

## Activation

The patch is included in the already staged Frame release `v1.0.22-bracer-20261119-165713`. Its updated receipt verifies 14 source/header/binary files. The current running daemon/native overlay remain on the earlier release during VR. Exit SteamVR normally or reboot the Frame to load the recovery code. The existing deferred activation unit restarts FrameWork after `vrserver` exits. The PC guided install bundle also contains the patched reader.

After activation, grab an unlocked monitor's top handle with Trigger, hold side Grip while turning the same controller, and release Grip to freeze orientation. Live acceptance of the reported rotation failure remains open until that gesture is repeated; the diagnostics did not establish that the recovery defects are its only possible cause.
