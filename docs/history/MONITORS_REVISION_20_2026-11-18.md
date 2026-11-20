# Monitors revision 20 — headset-side Grip relay

## Confirmed failure boundary

The user's paired capture recorded the right controller's physical Grip click
and value reaching `true` / `1` on the headset, both alone and while Trigger
grabbed a monitor. Both holds lasted roughly five seconds. During the drag the
PC helper continued receiving overlay mouse events but its controller actions,
including Grip, were unavailable and its Grip counters stayed at zero.

That is why PC binding and consumer changes did not resolve rotation: the streamed
PC input path does not supply the modifier during this interaction. This capture
establishes loss between physical headset input and the PC helper's action state;
it does not distinguish every internal streaming/SteamVR filtering stage. The
PC raw-feed reader also crossed a SteamVR restart, so its resting-only file is not
used as proof of a raw driver failure.

Evidence: `/tmp/framework-r20-buttons.jsonl` on Frame and
`/tmp/framework-r20-helper-input.jsonl` on the PC. The helper was revision 19 during
the confirmed test. The observed drag began around timestamp 1795049908.82; the
headset registered Grip with Trigger held around 1795049909.24–1795049914.95.

## Implementation

`framework/monitor_input.py` reads the physical input-server websocket already
used by SteamVR's controller visualizer. It subscribes only while the Monitors
watcher needs visible monitors, retains only Grip click/value, and neither creates
an OpenVR client nor injects input or changes bindings. The fixed loopback
connection validates the websocket handshake and reconnects on failure. Closing
the reader cancels its subscriptions. Touch/capacitive signals cannot enable
rotation. Input freshness and the native helper's tracked hand poses gate the
state, and tracking loss clears cached Grip.

The existing paired `/screens/docking` request carries left/right modifier state.
Grip is sampled immediately before sending, rather than using the previous
poll's state. It can be relayed before PC-to-Frame geometry alignment because
hand roles do not require a world-space transform. Existing pose-based placement
and desktop mouse handling are preserved.

Python and C++ validate the packet. It includes the Frame session, an increasing
sample ID and an echoed PC monotonic-clock reference. The PC ignores duplicate,
reordered, future-clock or delayed input. A lease expires at most 500 ms after
the referenced PC sample, preventing network or executor delays from renewing
old input. Origin changes clear the relay. Fresh physical Grip state overrides
the missing PC action; unavailable/stale relay input falls back to the existing
PC input path. Only the controller owning a grab can rotate it.

The protocol is capability-gated by `features.headset_grip`. Old helpers do not
receive the new input packet. Source health is available as `headset_input` in
the Frame monitor status; the PC reports `headset_known` / `headset_grip` per hand.
The input-server protocol is SteamVR's internal UI protocol; failure leaves it
unavailable with a status error and fallback, rather than changing global input
settings or interrupting SteamVR.

## Verification

- Final Python regression run: 439 tests across 37 isolated test-file processes,
  15 optional native skips, no failures. Logs:
  `/tmp/framework-monitors-r20-final-tests/`.
- Full opt-in monitor suite: all 32 tests passed. It covers the captured failure
  condition with every PC action unavailable, head-side Grip, wrist rotation,
  modifier release, hand ownership and relay expiry.
- A final native IPC test sent a real validated JSON Grip packet to the isolated
  helper, observed `headset_grip: true` while PC Grip stayed false, then observed
  automatic expiry. No live OpenVR client was created by these tests.
- Reader tests cover partial updates, squeeze hysteresis, a held Grip with ongoing
  device updates, stale feed, disconnect/disable/tracking loss, invalid values,
  websocket signature validation, packet schema, pre-alignment forwarding and
  sampling release immediately before transmission.
- All seven JavaScript test files passed, as did `git diff --check`.
- The exact production reader connected successfully to the real headset input
  service, reported both hand states, and shut down cleanly without VR_Init.
- The installed headset module/source hashes, running native executable, paired
  monitor status and all three FrameWork services were verified.

The software path is tested against the captured missing-PC-input condition.
Actual in-headset rotation still requires confirmation after revision 20 loads.

## Installation

Installed PC binary:
`~/.local/share/framework-pc/native/framework_screens`.
SHA-256:
`b90e90e7275551d774eed1acce20e6dad45af58fa85c13e4c9790fee4142eacf`.
The updated companion protocol/validator is loaded. Revision 18 action-binding
assets are unchanged. The old revision 19 helper, PID 4147046, remains connected
until a **normal SteamVR quit and start**, which loads revision 20.

At final verification the old capture session reported
`capture permission revoked or portal session closed`. It was not torn down or
automatically restarted. Normal SteamVR restart establishes a new capture session;
accept desktop capture if the portal requests permission again.

Active Frame release:
`~/.local/share/framework/releases/v1.0.22-monitors-r20-20261119013048-975155`.
Running Frame helper PID: 975944.
Native SHA-256 (native UI unchanged from revision 18):
`5b19d923a8b2aea17d450ca659ebd9a2c799812c2fb27e05dba5d9156d7d0e14`.
Payload manifest SHA-256:
`16bb6e8f144e4837b98e04841a6bae8db98492c482408d9259b6d0ba0b84b53e`.
The Frame service was activated with rollback and configuration backup at
`/tmp/framework-monitors-r20-config-5as34g49`. Revision 18 is retained for rollback.
Production source health reported connected/enabled with no error. The PC
companion and GUI services are active; SteamVR and its PC helper were not restarted
or terminated by the update. No additional live OpenVR client was started.
