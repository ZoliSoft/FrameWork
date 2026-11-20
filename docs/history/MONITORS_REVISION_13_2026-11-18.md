# Monitors revision 13 — padlocks and docking between systems

## Changes and diagnosis

Revision 12's padlock depended on a single overlay mouse-down. Revision 13 also
recognizes a fresh controller trigger press at the padlock's actual tip-ray hit.
Light analog pulls are supported. The existing aim dwell is retained; holding a
trigger, sweeping an already held trigger onto the padlock, or receiving a delayed
duplicate mouse-down cannot toggle it again. Laser ownership remains held until
release. The padlock target is 9 cm wide and receives priority over the picture.
Per-monitor input diagnostics expose accepted `lock_clicks` and
`trigger_lock_clicks`. Actual headset padlock acceptance still requires loading
the new PC helper and retesting.

Two concrete gaps in the previous docking path were corrected:

- A drag released over Steam or a PC monitor could leave the Frame helper without
  its overlay mouse-up, delaying finalization until the grab timeout. It now checks
  the owning controller's trigger release and finalizes through the same drop path.
- Command Bar return docking queried the Panel's currently attached window and
  skipped Steam while the Panel requested a monitor. Steam window geometry is now
  measured independently of the Panel's attachment.

Panel and Command Bar use one candidate search for monitor and local Steam targets.
Side targets accept overlap along the edge instead of one exact center. Top targets
choose left, center or right over broader regions. The full Panel also supports top
positions on both systems; it continues to support either side. The Bar uses the
top positions. Full-width ties prefer center.

A labeled outline shows the resulting placement while dragging. Release to attach;
drag away and release outside a target to stay free. The preview accepts no input,
uses a fixed-size texture and a fourth surface slot on the Frame helper's existing
Vulkan device. Moving among targets does not create another graphics device or
resize the preview's GPU images. Steam's local geometry is cached and reprojected;
the drag path does not enumerate every overlay handle.

Panel and Bar attachments remain independent, including a Panel on a monitor with
the Bar on Steam. The backend records explicit Steam Bar positions, and top Panel
placement is validated and saved. Queued settings cannot immediately undo a new
drop while its acknowledgement is in flight. A missing target hides its own bound
Bar without requiring the other component to change systems. Existing layouts
remain valid.

Monitors exposes the additional top Panel positions and explains the outline/drop
gesture. Alignment status is shown before the first attachment too. No keyboard,
second Bracer function, accessibility wheel or new controller shortcut was added;
those remain deferred for discussion.

## Verification

- Full Python suite: 422 tests completed successfully, with 14 optional native
  skips. The final focused bridge/alignment suite passed all 34 tests.
- Native/capture suite: all 27 tests passed. Subsequent focused checks passed for
  the final preview build and raw-trigger ownership behavior.
- All seven JavaScript test files passed. Wide and 350-pixel offscreen menu
  previews had no horizontal overflow.
- The actual Frame `PanelPose` implementation is compiled with isolated OpenVR
  stubs. Checks cover side and top drops, in-place detach, trigger release without
  mouse-up, monitor-to-Steam-to-monitor transfers, independent Steam Bar anchors
  while the Panel stays on a monitor, full-width center selection, off-center
  drops, rejecting distant/depth-mismatched drops and target expiry.
- Controller checks cover missing padlock mouse-down, light analog pulls, held
  triggers, delayed duplicate clicks, sweep-over rejection and release ownership.
- Both native builds and source whitespace checks passed. Tests do not initialize
  an additional live OpenVR client.

## Installation

Active headset release:
`~/.local/share/framework/releases/v1.0.22-monitors-r13-20261118192644-906756`.
Native SHA-256:
`edf058c5f1d69d2d3bfa4b616806936e7e258496e3eef61b681546adbfc74369`.
Payload manifest SHA-256:
`95720f2cc15d8031d9756453d8e80206f1f59d08f3c7bb6109a7cb35fdac3c50`.
Activation checked payload hashes, service health and monitor RPCs, with prior
release/configuration rollback retained. The live check also confirmed the
headset library selection and PC Apps consolidation remain intact.

PC revision 13 is installed atomically at
`~/.local/share/framework-pc/native/framework_screens`, matching the tested binary:
`068ad3923dadfc71dd6dc0a224928fc3d66f1b174c7c582584f40272fbf80d8d`.
The companion and GUI were reloaded. The connected helper remains revision 12
until **SteamVR quits and starts normally**. It was not independently killed or
restarted.

After the normal restart, retest padlock taps and repeated lock/unlock, Panel and
Bar drops between monitors and Steam, returning only the Bar to Steam while leaving
the Panel on a monitor, and release outside Framework's surfaces. Hold the headset
and a visible controller still briefly if Monitors requests alignment. Physical
controller feel and the rendered outline still require headset acceptance.
