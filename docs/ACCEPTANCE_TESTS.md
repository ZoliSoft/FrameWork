# FrameWork hardware acceptance checklist — v1.0.22 development

The release is **not accepted** unless tests below pass on an actual Steam Frame.
The test is intended to be reversible and to preserve other applications' functionality.
The [November 12 state review](history/STATE_REVIEW_2026-11-12.md) records SSH health and local test
results; the [roadmap](FrameWork_Master_Roadmap_v0.6.md) separates those receipts from
observed headset acceptance. Unchecked items remain open for the current build even
when an older build has a partial receipt.

## Installation and isolation

- [ ] Run `python3 frameworkctl.py preflight` from extracted package before install;
      both targets and bar landmark pass, no non-loopback debugger listeners.
- [ ] Install as `steamos` without sudo. Service activates without user-bus errors.
- [ ] Review competing services and fan overrides. If Framey or another fan controller is
      present, preserve its configuration and verify coexistence without two fan writers.
      Framey was inactive and no conflicts were detected in the November 12 review.
- [ ] No new LAN debug port exposures or modifications to Valve root files.
- [ ] `frameworkctl.py doctor` finds both local Steam main/bar targets.
- [ ] One blue/purple puzzle piece inside an octagon is visible; no separate folder buttons remain.
- [ ] The puzzle piece opens and closes the panel on alternating presses.
- [ ] Hovering the bar control shows `FrameWork`; it has no outer border when closed
      and highlights only while the panel is open or hovered.
- [ ] The gear opens settings; Back returns to the panel; × closes it.
- [ ] With Desktop, a game, and another utility selected in turn, the puzzle piece
      opens the native FrameWork panel over each without switching dashboards.
- [ ] The native panel accepts controller clicks, long press, drag, scrolling, and
      text entry through the SteamOS system keyboard (no FrameWork-drawn keyboard).
- [ ] Customization has a painter's palette icon. Preview Ember, Cancel, then Apply;
      confirm the panel and taskbar control use the chosen colors. Open Custom Themes,
      create and name two themes, change a color through the picker, then restart
      FrameWork and confirm both remain. Delete the active theme and confirm Classic
      becomes active.
- [ ] Owned Points Shop movies appear under Owned on Steam. Choose Download and Preview,
      confirm the preview plays while the prior startup choice stays active, then Set the
      video and cold boot to see it play. Choose Remove download
      and confirm Steam default is selected.
- [ ] Apply a non-Classic theme and turn on Apply System-Wide. Within a few seconds the
      Steam dashboard, taskbar, a menu, a tooltip, the keyboard, the volume popup and
      SteamVR settings use the theme; text and warning colors stay legible. Switch themes
      and confirm Steam follows. Turn the switch off (and separately choose Classic) and
      confirm Steam's own blue look returns everywhere. With it on, restart FrameWork and
      confirm the theme returns; exit FrameWork and confirm Steam's colors return.
- [ ] Startup videos appear in a closed dropdown with the current clip marked. Open
      Custom Boot Videos, save a folder on the Frame, and add a WebM from that folder.
      Confirm it previews with video and audio in the native panel before choosing Set.
      Reopen the tab and confirm the selection
      remains. Check an actual cold boot for playback, then remove the clip, confirm
      Steam default is selected, and verify a second boot.
- [ ] Hovering, clicking, and dragging do not make the panel flash or show the scene behind it.
- [ ] The move handle and resize corner follow the controller; Text Size and Reset Panel work;
      size and relative position are the same after closing, reopening, and restarting SteamVR.
- [ ] The native panel opens in front of you, stays put when you turn your head, and
      remains visible and clickable both with the Steam dashboard open and closed.
      Thumbstick/trackpad scroll moves the list in the expected direction.
- [ ] VR frame-time/CPU/RAM baseline captured before and after service activation.

## Functional folders

- [ ] Existing 'Utilities' folder and newly created 'Development' folder both appear in the panel.
- [ ] Folder click expands and collapses contents in place without replacing the panel page.
- [ ] Add Perf to Panel apps without creating a folder; it persists after panel close and service restart.
- [ ] Assign Auxiliary Button Configuration to Utilities.
- [ ] Assign Knockthrough to Utilities and Perf to Development. Give a custom name
      in the global Add form, or hold a tile and use its gear to rename it.
- [ ] Refresh thumbnails or reopen the dashboard; memberships remain matched
      despite changing thumbnail `cachebust` values.
- [ ] Members appear as icon tiles. Unavailable items are disabled.
- [ ] Tap a tile: existing Steam window is activated without double-launching.
- [ ] The global + offers app, destination, and optional display name in one form.
- [ ] The global + also creates folders; Settings does not offer folder creation.
- [ ] Unlocked folders show a rename gear and drag handle. Reorder folders and confirm
      their new order persists after the panel closes and the service restarts.
- [ ] Drag an assigned app tile onto the bottom trash control. It is removed from
      FrameWork and its original Dashboard icon returns when consolidation is enabled.
- [ ] No per-folder or per-panel Add buttons remain.
- [ ] The global + lists Steam's **+ → Launch program** entries (Chromium, SteamOS Desktop)
      even when closed. Add Chromium; close it; its tile keeps its icon and launches it.
- [ ] With Chromium running and consolidation on, its bar icon is hidden with no blank
      slot; tapping its tile brings the window forward rather than opening a second copy.
- [ ] With consolidation on, launch a grouped program (e.g. Chromium) from its tile or the
      Steam + menu: its icon never appears on the taskbar, not even briefly.
- [ ] Tap a running program's tile repeatedly (also while it is still starting): one copy
      only; the open window comes forward. Its × closes it, as Steam's taskbar Close does.
- [ ] Enable consolidation, update/reinstall FrameWork, restart Steam: it is still enabled.
- [ ] Native panel, free: the corner changes width and height independently; the top bar moves
      it; sizes persist after closing and reopening. Every control can be clicked at any size.
- [ ] |← beside the lock: the panel docks to the right of Steam's window, same top and height,
      and the button is lit. Move or resize the Steam window: the panel follows and resizes.
      The corner now changes only the width. |← again or dragging the top bar detaches it.
- [ ] The panel appears immediately when the FrameWork bar button is pressed, including the
      first press after an update or reboot.
- [ ] Unlock the layout; drag a tile before another tile to reorder it and drop one
      on a folder to move it. Short taps still open available apps.
- [ ] Hold a tile without opening it; a small themed gear appears. Use it to rename.
- [ ] Lock the layout; drag and customization controls disappear.
- [ ] Move an icon from one folder to another, then remove it from a folder.
- [ ] Before opening any assigned app from FrameWork, enable consolidation; the
      checkbox stays checked and all assigned, matched originals hide immediately.
- [ ] Start or stop an unrelated app; assigned matches and checkbox state remain stable.
- [ ] Confirm Steam bar retains native app/navigation actions. With Hide Migrated System
      Tools on, only covered system controls and a fully migrated empty Quick Access
      area hide; switching an item off or stopping FrameWork restores its native access.
- [ ] Disable consolidation; all original entries return immediately.
- [ ] Previously assigned Headset Battery appears unavailable; remove it from the saved
      folder. Battery is not an app candidate; its native system control may be hidden
      only while the enabled Command Bar supplies it and migrated-tool hiding is on.
- [ ] Disconnect the main panel or stop FrameWork; originals return.
- [ ] Close/quit a grouped utility; folder updates status, app lifecycle unaffected.

## State persistence and recovery

- [ ] Close and reopen Steam UI without losing folder names or memberships.
- [ ] Restart SteamVR; allow FrameWork to reattach and restore the puzzle-piece button.
- [ ] Reboot Steam Frame; user service automatically starts and layout is unchanged.
- [ ] Restart FrameWork service; UI restores without affecting Framey.
- [ ] Kill FrameWork daemon; after watchdog expiry hidden icons restore.
- [ ] Test removal; no Steam or other app files removed, layout retained by default.
- [ ] Reinstall; previous layout returns.
- [ ] Test a real SteamOS/SteamVR update on a recoverable test setup and rerun all checks.

## v1.0.22 panel, controls and appearance

- [ ] Native panel remains visible at rest and during hover/click/drag without flashing or
      overlapping Steam. Correlate this boot's Qt graphics initialization warnings with
      the final renderer path; document recovery or fix the failure before sign-off.
- [ ] Dock on each side of a tilted/curved Steam window; move and resize Steam, switch
      to PC Desktop and taskbar-only streaming, and summon the taskbar repeatedly.
      Alignment, gap and pointer hit mapping stay correct without accumulated drift.
- [ ] Detach the Command Bar, move it, change its width with the end handle, return it,
      and detach again. Pose/width/dock persist across panel close and service restart.
      Return Command Bar recovers it; each window-top dock position and full width work.
- [ ] Resize panel and bar independently, narrow and wide; edges follow the controller
      smoothly, curvature remains consistent and every control remains clickable.
- [ ] Tapping the open module tab collapses to the rail; hide/show and restart preserve
      the collapsed choice. Grip and resize controls occupy the visible surface.
- [ ] Opening a module from the rail slides the Panel out of it, and ✕ or its tab again slides it
      back in, smoothly in the headset (no flash of an empty or half-drawn panel) and in the PC app.
- [ ] Customization's theme cards keep all four colour dots inside at every Panel width (narrow
      to wide, headset and PC app).
- [ ] Bracer: closing a module (arm button again, ✕, or from the PC preview) leaves the arm out;
      only the FrameWork button retracts it. With Retract When Out of View on, turning the wrist
      away for about 1.5 s retracts everything; with Retract After set, the arm retracts after
      that long with no module open, and not while a module is open or a button is touched.
- [ ] Icon, Text, Clock and Battery S/M/L choices persist. Clock follows Steam's format;
      battery percentage, charging and plugged-in marks match the actual power state.
- [ ] Audio and microphone sliders change the corresponding default PipeWire device
      live; mute/readback work and absent devices report unavailable.
- [ ] Notification count/list match Steam; view opens the correct Steam destination,
      dismiss asks for its second tap, viewing updates viewed state and Mark All Read works.
      Only one of notifications, audio and streaming cards remains open at once.
- [ ] Streaming card shows correct single-/multi-link quality/loss/ping and themed pips.
      Start targets the selected reachable host; Stop requires confirmation and ends
      the stream. Missing/offline hosts do not appear available.
- [ ] Toggle every Command Bar item and migrated-tool hiding; all matching native controls
      restore when coverage is removed, the UI disconnects or FrameWork stops.
- [ ] Passthrough tint/content matching and each Chaperone appearance control visibly
      affect SteamVR, read back correctly and restore previous values. Verify text,
      bounds and keyboard readability with HEV and High contrast themes.

## Cooling deployment and safety

- [ ] Update the root wrapper through the privileged installer with stock recovery available;
      verify `/var/lib/framework-cooling/{controller,cooling,conflicts}.py` against source.
      November 12 inspection found older controller/cooling files and no conflicts helper.
- [ ] Confirm one fan writer, named profile save/select/remove, Custom floors, Stock restore
      and disabling Cooling. Reboot and verify the intended profile and ownership.
- [ ] Exercise conflict/sensor/config/fan-feedback failures, wrapper/service failure and
      watchdog recovery under the existing Cooling safety procedure; record actual stock
      restoration and sustained thermal readings. A single normal sample is insufficient.

## PC companion, updates and backups

- [ ] Exercise Dashboard/Utilities/Settings twelve-column card placement, resize, collapse,
      persistence and embedded Frame Controls, including unavailable Frame/PC states.
- [ ] Check SSH reconnect and connection reuse; hidden tray checks use the reduced polling
      rate and no Dashboard widget polling. Measure CPU/memory/network with window open/hidden.
- [ ] Verify manual two-way clipboard, file sizes up to the supported limit, multiple files,
      duplicate names, nested browsing, confirmed deletion, interrupted transfer and full disk.
      Record the current generated-name collision behavior and partial-file limitations.
- [ ] Verify `Root/Splash_Images` migration, PNG validation/preview and combined log ZIP output.
- [ ] Test Frame-only and PC-only update offers, dismiss/recheck, invalid or unavailable
      authenticated metadata, interrupted install/rollback and PC restart after staging.
- [ ] Save Frame JSON backup and restore with confirmation; changed layout/placement return,
      prior Frame settings are retained, retention is bounded and tokens are excluded.
- [ ] Save/restore combined PC ZIP and PC-only ZIP with Frame unavailable. Test malformed,
      oversized and partial archives, PC restart and failure between PC and Frame restore.
      Document that assets and full SteamVR appearance state are not restored by settings backup.
- [ ] Add and verify recovery of replaced PC settings before closing backup hardening;
      current PC restore lacks that safety copy and combined restore is not atomic.

## Streaming-only Tweaks

- With no PC stream, Tweaks shows the "Not streaming" note; Multi-Link, foveated area,
  foveated sharpening, sharpening, highlight, eye-tracking sharing and OSC show their
  configured values but cannot be changed. Eye tracking, dominant eye and dominant-eye-only
  stay editable. Start a stream: the same controls become editable within one refresh.
- `set_vr_setting` for a streaming setting outside a stream returns "Start streaming from
  your PC to change this setting" and writes nothing.
- With the PC companion offline, Tweaks shows the last-read PC values, read-only, with
  their read time.
- Desktop app VR Link page: controls are disabled with a note until the Frame reports a
  stream (`streaming_status`), then enabled.

## Performance acceptance

- [ ] Compare VR compositor frame times, CPU/RAM and interactive response to baseline.
- [ ] Run demanding local VR game and PCVR stream with FrameWork enabled/disabled.
- [ ] No measurable sustained frame-time regression beyond normal test variance.
- [ ] Observer/injection loops do not produce repeated errors or constant mutation work.
- [ ] Update changes fail closed and do not create an invisible/unreachable app icon.

## Known open risks

1. v1.0.17 had an invisible/flashing/overlapping native-panel regression. v1.0.21
   restored native installation by default; v1.0.22 changes docking, detached textures
   and resize further. November 12 SSH health and a running helper do not establish
   visual recovery; visibility, controller input, scroll and placement remain gates.
2. Programmatic click may not fully reproduce Valve's special VR input/overlay semantics.
3. Adding DOM nodes inside Steam's React-managed bottom bar may conflict with future UI
   reconciliation; real headset tests are essential.
4. Drag, long press, and keyboard input need a headset controller test. Local DOM
   and synthetic native-input tests do not prove Steam's actual pointer behavior.
5. App consolidation covers matched running-app controls. Migrated system-tool hiding
   is a separate Command Bar option and needs its own coverage/restoration checks.
6. Normal SteamOS updates typically retain user home data, but this is not a substitute
   for testing upgrades and exports. Factory resets are not covered.
7. App consolidation defaults off, while migrated system-tool hiding defaults on.
   Verify access and restoration for each. The reviewed live Frame has both enabled.
8. The installed root Cooling wrapper predates the current source. Matching the user
   release does not update privileged code; accept these installations separately.

**Required next diagnostic if any step fails:**
`python3 ~/.local/share/framework/current/frameworkctl.py snapshot`
Review `~/Downloads/FrameWork_dashboard_snapshot.json` before sharing.
