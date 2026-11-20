# Bracer editing, cross-monitor dragging, and headset hang investigation

## Report and activation evidence

The user reported an unresponsive Frame, inaccessible bracer placement/fit controls,
desktop window drags stopping at monitor boundaries, and sluggish panel interaction.
The user confirmed these observations were **before** the forced reboot at about
18:48 PST on November 19.

The previous boot ran native overlay PID 2781 from
`v1.0.22-monitors-r22-20261119063857-1040906`, not the staged octagonal bracer
build. After the reboot, PID 2969 loaded
`v1.0.22-bracer-20261119-165713`. This establishes why testing before the reboot
did not exercise the new bracer implementation; it does not explain the hang.

## Changes

- A desktop drag retains its original button-owning pointer/session while the
  held controller's ray moves over another picture. After all monitor surfaces
  update, the nearest eligible picture receives motion in its own logical
  coordinates. The original picture's extrapolated/clamped ray no longer pulls
  the cursor back to its boundary. Re-entering a picture forces a fresh motion
  even when the coordinate matches its previous hover.
- Button-up events on a different picture go back to the original pointer,
  with controller ownership checked. Tracking loss, hide, arrange mode, and
  session shutdown still release the original button. Target pictures receive
  no replacement presses, releases, or scrolling during the drag.
- Bracer settings put an explicit **Edit Bracer** switch above the controls.
  **Fit** opens with scale, length, radius, translation and rotation; enable,
  launcher and hand settings are in **Behavior** while an apparatus is enabled.
  A disabled secondary bracer still presents its enable switch immediately.
- Unlocked buttons offer laser editing even with touch activation selected.
  Touch-only quick clicks while editing do not activate the button.
- Laser landing uses the controller model's tip and aim direction, matching
  the visible laser, rather than the controller tracking origin and raw -Z.
  Moving the landing by rotating the controller counts as a drag as well.
- Unchanged cuff transforms, widths, and visibility are cached. SteamVR tracks
  the controller-relative surfaces itself, avoiding 24 repeated IPC calls per
  frame per visible cuff. Dirty page capture requests are coalesced and honor
  the existing capture cadence, avoiding duplicate queued synchronous grabs.
- The live bracer preview remains in the PC preview pane. Headset settings
  continue to use the dedicated settings UI without an embedded preview.

Monitor helper revision: **26**. Native replacements activate on the next normal
SteamVR session on their respective device; the update does not terminate a live
OpenVR client or reconnect capture sessions.

Installed PC UI and staged revision 26 binary were verified by SHA-256. PC helper
PID 1452395 remained on revision 25 during installation with capture continuing.
The Frame candidate is `v1.0.22-bracer-drag-20261119-190501`; compilation succeeded
on the Frame and PID 2969 retained the previous runtime. A user service waits for
normal Frame SteamVR exit before restarting FrameWork into the selected release.

## Hang evidence and limits

Saved on the PC:

- `/tmp/framework-frame-hang-previous-boot-20261119.log`: complete previous boot
  journal (about 17 MB).
- `/tmp/framework-hang-steamlogs-20261119.tgz`: Frame compositor, server,
  FrameWork client, XR service and streaming logs saved after reboot.

The previous boot journal ends abruptly near 18:47:16. The compositor file
continues to 18:47:21. Recorded panel copies around 18:46:46 took up to 95 ms;
wrist copies took 44–59 ms. The compositor also logged signal-thread timeouts,
frequent input-focus changes, and a mouse button count/state mismatch near the
end. There was no recorded late kernel GPU fault, OOM kill, watchdog failure or
application coredump establishing the cause. The post-reboot Steam assertion
dump is not evidence of a pre-reboot crash.

**The hang's root cause is unresolved.** The changes address reproducible input
and UI work, not a demonstrated system-freeze cause. Hardware acceptance of
cross-screen window dragging, eight-face placement, and improved perceived
responsiveness remains necessary after native activation.

## Validation

- Python suite: 476 tests run successfully, including 20 optional skips.
- Native monitor suite: 38 tests passed using isolated fake OpenVR, D-Bus,
  PipeWire and Vulkan fixtures, without connecting a new live VR client.
- UI suite: 16 tests passed, including the headset editing controls and existing
  PC free placement, collision rejection, fit and second-arm behavior.
- EIS input fixture passed with real libei/libeis IPC and distinct monitor regions.
- Native bracer fixture verifies all eight model-tip laser landings, transformed
  touch geometry, touch-only editing laser availability, and no repeated cuff
  transform/width/show calls for unchanged geometry.
- Offscreen companion rendering checked at 1400×920 and 880×740 with no page
  overflow; Fit controls and the separate preview were visually inspected.
