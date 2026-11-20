# Panel, Bracer and PC interface revision

## Navigation

The shared Settings interface now has four tabs on the Frame and PC:

| Tab | Contents |
| --- | --- |
| General | Interface sounds; Streaming connection and quality; Eye Tracking and PC sharing |
| Panel | Appearance, icon/text size and navigation side; Command Bar and its items; Docking; Apps |
| Bracers | Independent arm selection, fit and handle, button placement/actions, module panel and behavior |
| System | Module/service switches, including both monitor switches; Storage & Backup; About and exit |

Tweaks contains PC Desktop protection/repair and SteamVR compatibility, Screenshots, and Integrations. Streaming and eye-tracking preferences are under Settings. Screenshot folder/Steam-library preferences and VRChat mute/OSC destinations moved out of Controls; OSC eye/face sharing is under Tweaks → Integrations. Existing saved configuration and action bindings are retained.

Controls → Preferences configures two to four brightness steps with large minus/plus controls in 5% increments, plus a default preset. No comma-separated keyboard entry is required.

## Panel and Bracer organization

The Panel's padlock unlocks both application tiles and module navigation. Drag a module button to the landing line to reorder it. Locking prevents changes; Settings remains last. Alt+Up/Down also moves the focused module while unlocked. The old Settings → Buttons tab is removed.

Framework and module buttons share S/M/L dimensions: 3.5, 4.5 and 6 cm. Saved legacy module presets migrate once to their matching Framework dimensions; slot packing resolves collisions. A migration marker prevents repeat scaling. Custom sizes remain identifiable.

The PC preview uses the native cuff pose, saved slots, tapered surface normals, artwork rotation and exterior viewing angles. Button planes are projected from their actual native axes. Back-facing buttons are hidden and cannot receive clicks. Camera orientation remains independent of changes to the apparatus pose.

Rotation reuses the existing geometry and artwork and coalesces pointer events with animation frames. It no longer rebuilds the model, glyph gradients and camera controls for every pointer event. An orientation tie-breaker now avoids floating-point sign flips when the arm axis is almost perpendicular to controller Z.

## Steam compatibility and passthrough

Current Steam VR audio is read from `vrAudioSettingsStore`, with distinct headset, audio mirror and microphone channels. Each control writes its corresponding Steam method and preserves that channel's other fields. The mirror appears when Steam reports it available. The historical PipeWire backend and Quick Access speaker detection remain supported; the new standalone Steam volume button is also recognized. A transient failure of the modern store does not silently redirect an audio control to a different legacy device.

Knocks now prefer SteamVR's actual visible Room View state over its manual `enableConstructRoomView` setting. Live inspection reproduced the relevant distinction: Room View showing while its manual toggle was false. An explicit off action in that forced state uses Steam's session out-of-bounds play permission and then sets Room View off. Persistent boundary/camera settings are not changed. Confirmation checks actual visibility, and older Steam builds retain the mailbox/event/settings fallback.

## Validation

- Python: 495 cases across 43 isolated modules, with 22 optional skips. The size-migration fixture was corrected and its full ten-case module rerun successfully; the remaining modules passed.
- All seven JavaScript test files passed, including 20 main UI scenarios, Panel pointer/keyboard reordering, menu migration, brightness editing, modern audio channels, and preview node reuse/exterior visibility.
- 144 preview cases matched native positions, surface normals and artwork axes across both arms, scales, tilts, facets and flare.
- All 36 real native WebEngine module layouts filled their arm viewports and acknowledged resizing.
- Actual PC Window layouts passed wide (1400 × 920) and narrow (880 × 740) checks without horizontal overflow or JavaScript errors.
- Same offscreen 400-event rotation burst: previous implementation 604.3 ms and 5,200 added nodes; replacement 1.3 ms dispatch plus one 0.4 ms paint, with no new geometry/artwork nodes. This is a renderer/event-burst measurement, not a headset frame-rate claim.
- Live SSH recovery restored Panel and Bracer controls after a simulated initial outage. Installed source hashes match the tested source. Live Steam audio and Room View reads succeeded without changing their values.

Physical knock behavior outside the playspace and interaction comfort still require an in-headset check. No remote camera toggle or additional OpenVR diagnostic client was used for that verification.

## Installed state

PC services and interface updates are installed. At installation, monitor helper PID 1790927/revision 27 continued capturing and the monitor configuration was preserved.

The Frame compiled and staged this release while retaining the running overlay:

`/home/steamos/.local/share/framework/releases/v1.0.22-panel-bracer-revision-20261119-234807`

Following a normal SteamVR session change, final verification found the new native overlay active as PID 102691, with `framework.service` active. The activation watcher had finished. The PC monitor helper was no longer running at that final check; the update did not restart it or change its saved configuration.

The preceding selected release was `v1.0.22-bracer-touch-handle-20261119-224925`. Deployment receipts are stored in `~/.local/share/framework/panel-bracer-revision-update-20261119.json` on the Frame and `/tmp/framework-panel-bracer-revision-pc-installed-20261119.json` on the PC. Final source/runtime verification is `/tmp/framework-panel-revision-verification-20261120.json`.
