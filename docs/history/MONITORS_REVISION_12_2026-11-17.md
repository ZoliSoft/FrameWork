# Monitors revision 12 — direct interaction, docking and startup

## Diagnosis and changes

Revision 11 retained monitor pictures in Dashboard/passthrough but still used
`IsDashboardVisible()` to hide controls and disable controller desktop input.
That blanket restriction is removed. Pictures and all five control overlays opt
into Dashboard visibility. The existing controller-aim dwell, held-button ownership,
tracking-loss release and shared laser gate remain in place.

The Panel can now be dragged to either rendered monitor edge and released to
attach. Its move handle also works while docked: dragging away detaches in place.
Menu undocking leaves it in place too. The Command Bar can be dropped above a
monitor's left, center or right. Panel and Bar targets are independent, including
different monitors. Existing Panel Settings commands update the same selection.
Bar width chosen by dragging is preserved when attaching.

Calibrated candidates are supplied before any menu attachment is selected, using
the existing PC and Frame OpenVR connections. Candidate poses are bound to the
Frame session/recenter revision, expire after 750 ms, and clear immediately on
recenter. An older network response cannot overwrite a newly selected attachment.
No remote overlay handle is treated as a Frame-local handle.

Corner resizing gently matches the **displayed height** of a nearby, similarly
facing monitor, preserving each source's aspect ratio. Acquisition is within 2%
(at least 1.8 cm in width); release is beyond 5% (at least 4 cm). The raw controller
position keeps advancing while snapped, so continued dragging passes through it.
Removing/hiding a neighbor releases its snap target. The opposite corner stays
anchored, including on tilted and curved monitors.

Monitors has one consolidated view with visibility, lock and docking controls.
Width, curvature and tilt are under **Fine Adjustments**. Docking alignments fit
narrow Panel/Bracer layouts. Revoked sharing gets a recovery instruction.

Steam's current PC tabs have vector icons, and a newly started stream may have no
image thumbnails at all. App-strip discovery now accepts verified tab metadata.
The remote `Steam` tab maps to the stable `stream:library` identity, matching
existing PC Apps assignments. Older `stream:steam` settings migrate without
duplicating an already assigned Library entry. PC Desktop retains its identity.

For each new streaming tab session, a visible PC tab defaults to the headset's
own Steam/Library tab once during the initial 12-second window. Subsequent tab
choices remain untouched. This watcher also runs while the Framework Panel is
closed. The headset tab is identified separately from the PC tab run.

## Verification

- Python suite: 419 tests completed successfully, with 14 optional native skips.
  The final focused bridge/startup suite passed all 32 tests, including the added
  closed-Panel startup regression.
- Native/capture checks: 26 existing tests plus the new actual-PanelPose test
  passed. The latter compiles the real Frame placement implementation with
  isolated VR stubs and checks both edge drops, in-place undocking, moving a
  docked Panel, independent Bar anchors and target expiry. It never initializes
  a live OpenVR client.
- All seven JavaScript test files passed, including vector-only tab discovery,
  stable Library identity, Panel/Bracer controls and fine adjustments.
- PC and headset native builds passed. Wide and 350-pixel offscreen previews had
  no horizontal overflow. Source whitespace checks passed.
- Live headset check: PC Desktop and PC Library appear as candidates; both
  original PC toolbar buttons have the consolidation hiding attribute. The
  selected tab is the headset library (`pc_tab: false`).

## Installation and remaining headset checks

Active headset release:
`~/.local/share/framework/releases/v1.0.22-monitors-r12-20261118071933-746565`.
Native SHA-256:
`bb370e95f4e0f8b0d925fc7761aacf5fa5958677124b4ca89d6224196cfeb7f1`.
Payload manifest SHA-256:
`6cf803dc23650d7a66d3413f96db1c79cfebd56281e3e3cbfe9f4c4b4495bba7`.
Activation checked payload hashes, native architecture, service health and monitor
RPCs. The previous release is retained; configuration rollback accompanies activation.

PC revision 12 is installed atomically at
`~/.local/share/framework-pc/native/framework_screens`, matching the tested candidate:
`76db0d343a2530efacf1b10045c1b29a05f1f110d21f879b68b1b45b3068473b`.
The companion and GUI were reloaded. The currently connected helper remains revision
11 until SteamVR quits and starts normally. It was not killed or independently
restarted.

The live revision 11 capture reports **permission revoked or portal session closed**
on both monitors, with desktop input unavailable. This is separate from Dashboard
input gating. A normal SteamVR restart loads revision 12 and reconnects capture;
approve screen sharing and mouse control if prompted. No permission bypass or forced
VR-client disconnect is attempted.

After restarting, verify handles and mouse/scroll input during passthrough, Panel
and Bar drag attachment/undocking, mixed-aspect monitor height snapping and breakaway,
and the library default on a fresh SteamVR launch. Physical controller feel remains
subject to headset acceptance.
