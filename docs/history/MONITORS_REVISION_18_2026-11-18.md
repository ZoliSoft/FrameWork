# Monitors revision 18 — return/release lifecycle and Frame Grip

## Command Bar

Returning the Bar to the Panel reset native `barH` to zero. The dedicated Bar page
remained alive and remembered its last reported height; detaching it again with
the same layout did not emit another size event. `copyBar` requires a positive
height, so rendering could stop indefinitely. The native helper now retains the
page's measured height and explicitly asks the reused page to announce its size
when entering Bar mode again.

Detachment also restored the Bar's previous room pose, which could be behind the
user or on a distant monitor. Each release now captures the current Panel anchor,
clears the previous monitor/Steam dock and releases a free Bar beside that Panel.
The anchor survives the asynchronous page-size handoff. A `free` docking
acknowledgement no longer cancels pending release placement. The resolved pose is
saved after placement. Saved placement still supports reopening a Bar that is
already detached; the explicit Return → Detach sequence creates a new release.

## Rotation evidence and binding change

The running revision 17 helper had loaded its explicit action manifest and Frame
binding successfully, with error zero. Its monitor counters still recorded zero
Grip frames despite many move events. Reading SteamVR's binding web service
confirmed the active controller type and selected binding file.

Valve's installed `vrlink_legacy_bindings_frame_controller.json` binds Grip using
one `trigger` source with both `click` and `pull`. Revision 17 used a separate
threshold-based `button` source for the digital modifier. Revision 18 matches the
shipped Frame binding: native Grip click drives Rotate, and pull drives squeeze,
with no replacement click threshold. The separate bumper binding remains.
The helper diagnostics additionally distinguish whether each modifier action is
active, the digital Grip click, and Trigger state.

The corrected binding was parsed and selected through SteamVR's existing binding
editor service. The selected URI is now
`file:///home/veratus/.local/share/framework-pc/native/input-r18/bindings_frame_controller.json`.
The live helper remains revision 17, PID 4053027, and can use the new binding
without restarting SteamVR. Its action names are unchanged. The revision 18
executable and diagnostics load on the next normal SteamVR restart.

A temporary, read-only subscription to SteamVR's existing input-debugger mailbox
and polling of the helper's private status socket captured only resting input and
then controller disconnection. Both readers exited and the mailbox subscription
was cancelled. No press was captured while the user held the reported button.
Consequently the binding correction is a candidate fix; rotation is **not yet
verified on hardware**, and the exact point at which the user's press is lost
still needs a live comparison. The requested clarification about side Grip versus
upper bumper remains unanswered at deployment.

The shipped compositor binding also maps **both Trigger and bumper** to pointer
lock, so treating `VREvent_LockMousePosition` as a rotation modifier would rotate
on ordinary Trigger movement. That shortcut was not implemented.

## Validation

- All 430 Python tests completed across 36 separate test-file processes, with
  15 optional native skips and no failures. Logs:
  `/tmp/framework-monitors-r18-test-files/`.
- The combined Python runner hit the recurring PySide cleanup crash. Fault
  handling identified `Shiboken::BindingManager::runDeletionInMainThread` and
  QtWidgets deletion during an asyncio runner's shutdown. Separate test-file
  processes avoid that cross-suite cleanup problem; no application workaround
  was added for it.
- The complete opt-in monitor suite passed all 32 tests in 93 seconds using
  isolated OpenVR/capture fixtures. It includes actual Frame placement code,
  click-only Grip with zero analog squeeze, button ownership, scrolling, capture
  lifetime, installation checks and the real offscreen Qt Bar page.
- The real Bar page re-announces an unchanged 56-pixel height after hide/show;
  release tests reject an old off-screen pose and use the Panel's new location
  on repeated release.
- All seven JavaScript test files and `git diff --check` passed.

## Deployment

Installed PC binary SHA-256:
`4ff1085af6c31e467407565300e2d3dd90d726a164128dc8a9485e345d0a1814`.
Binding files in `native/input-r18/` were verified against source before selecting
the new Frame binding. The first live-selection request used the wrong request
encoding and was rejected without changing selection. The corrected request uses
the binding editor's own JSON format; the selected URI and unchanged helper PID
were verified afterwards.

Active Frame release:
`~/.local/share/framework/releases/v1.0.22-monitors-r18-20261119001711-961235`.
Running native helper PID: 961833.
Native SHA-256:
`5b19d923a8b2aea17d450ca659ebd9a2c799812c2fb27e05dba5d9156d7d0e14`.
Payload manifest SHA-256:
`38703cff3bb717e12a64528da7a59e1a2da57b088d1553a5448fcd9be2694535`.
The payload includes the revised `native/bar.html`. Activation checked hashes,
monitor RPCs, the running executable and service health. Previous release 17 is
retained, with configuration backup at `/tmp/framework-monitors-r18-config-2vqt2bvr`.
Both PC services remain active. SteamVR and the connected PC helper were not
restarted or terminated, and no additional OpenVR client was launched.
