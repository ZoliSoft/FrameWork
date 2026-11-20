# Frame Controls interface comparison — 2026-11-12

The **Frame interface is the design and behavior reference**. PC Frame Controls already uses the same shared panel script, but its wrapper and transport omit native controls, change the presentation and leave some state/assets unsynchronized. Matching version numbers do not establish interface parity.

## Implementation status (November 12, late evening)

Implemented on `dev`, deployed to the Frame and the PC, and covered by local tests (245 Python, 7 JS files). The bidirectional headset/PC acceptance in "Recommended implementation order" step 4 is still open.

| Item | Status |
|---|---|
| Text Size, Panel Gap, Control Bar Gap, Control Bar Width, Reset Panel, Return Control Bar, Control Bar detach/return icon | **Done.** `main_ui.js` `panelControls()` uses the native panel in the headset. On the PC it uses the headset's saved `panel_state` (new in `get_state`) and the new validated `panel_action` RPC (`zoomTo`, `strip`, `stripPlace`, `reset`). The running helper applies these through a new `panel` stdin message, open or closed, and reports its placement back. Without a running helper they change the saved placement. `window.frameworkPanel` still means only the native host, so the four other native-only uses (theming the root, tab height, hiding when the page is hidden, the video source) are unchanged on the PC. |
| Exit FrameWork | **Recorded exception:** headset-only. The PC bridge and the desktop socket keep rejecting it. |
| Headset changes do not refresh the PC page | **Done.** `publish()` advances `state_serial`, and `desktop_status` carries it. The PC refreshes the embedded page when the serial changes, when the Frame answers again, and when the tab is shown again. Unchanged state is not re-rendered. A field being typed in on the PC keeps its edit until it loses focus. When the Frame stops answering, the page says it is showing the last known settings. Placement changes made in the headset (docking, bar, text size) now publish too. |
| Running-overlay thumbnails | **Done.** The desktop socket passes full state replies through the same bounded `OverlayWorker.native_state()` conversion as the headset panel. Verified live: three running overlays arrived as PNG data. |
| Splash preview needs a matching PC file | **Done.** Previews on the PC fetch the selected Frame PNG over SSH into `~/.cache/framework-pc/splash`, keyed by Frame path, size and modification time (new `modified` field). The copy is checked for exact size and as a readable image. Failures show a message. PC filename/size matching is removed. |
| Opening the splash section uploads PC files | **Done.** The silent upload is removed. **Copy PNGs from this PC** is an explicit button that reports how many files were copied or skipped, and shows any error. The bug that recorded files as sent before the copy succeeded is gone with it. |
| Video preview cache freshness | **Done.** The cache key includes the movie's size when known, and the copy must match it. Without a size, a cached copy is reused for one hour. |
| Collapse preferences | **Recorded decision:** they remain per-device presentation preferences (`localStorage`). |
| Clock time zone | **Done.** `strip_status.clock.zone` carries the Frame's IANA zone. The PC formats the bar clock in it; the headset is unchanged. |
| Card/tab styling and spacing | **Done.** The PC wrapper uses the Frame's 18 px borderless cards, borderless clock/battery tabs and the Frame's 16/14 px spacing when the bar sits on the panel, over a darker backdrop so the cards read as separate. Grip clearances are not copied, because the PC has no grips. |

## Review evidence and limits

- Read the deployed Frame's current UI state and nine status endpoints over SSH. All ten read-only requests succeeded. No settings, media selection, fan profile, service or application code was changed.
- The live Frame's `modules/dock_folders/main_ui.js`, the checkout and the installed PC `main_ui.js` all have SHA-256 `bfddd44a2af6455a3f85e5f12be82d96cc0e5aca965776afbd6dd2d7559e84d1`. The installed PC HTML wrapper also matches the checkout. These differences are present with matching source versions.
- Rendered both HTML wrappers in a local browser using the same captured live responses. Compared controls across Apps, Cooling, Diagnostics, Devices, Customization, Tweaks and Settings, including a narrow Settings viewport. Device-changing requests were not forwarded. The PC Qt channel was substituted with captured responses; the Frame native bridge was represented by its HTML API and captured placement state.
- These are wrapper/DOM renderings at a common browser scale, **not headset compositor captures or an end-to-end Qt/SSH interaction test**. The saved headset zoom is 0.81; these reference images use a common scale of 1 for comparison. Live media playback and all nested dialogs were not exhaustively exercised.

Settings reference renderings: [Frame](reviews/2026-11-12-frame-controls/frame-settings.png) · [PC Frame Controls](reviews/2026-11-12-frame-controls/pc-settings.png).

## Missing controls on the PC

`pc/frame_panel.html` sets `FrameWorkDesktop` but does not define `window.frameworkPanel`. The shared UI checks for that object before rendering the following controls. Consequently, they disappear on the PC even though they are valid settings/actions for the connected headset.

| Frame reference | PC difference | Required PC change |
|---|---|---|
| Interface → Text Size, S/M/L | Entire row absent; PC has Icon, Clock and Battery Size only | Expose the Frame's saved native zoom and allow the same three choices to update the headset. Do not substitute a PC-only browser zoom for the headset setting. |
| Interface → Panel Gap | Stepper absent | Show the same value, units, range and 0.5 cm adjustments; use the existing validated `set_panel_gaps` RPC. |
| Interface → Control Bar Gap | Stepper absent | Show and update the same headset setting through `set_panel_gaps`. |
| Interface → Control Bar Width, Panel/Window | Entire row absent | Expose native bar dock/width state and a validated remote command equivalent to `stripPlace`; preserve the source UI's selected-state rules for a manually sized bar. |
| Panel Size and Position → Reset Panel | Section and button absent | Add a bounded remote equivalent of native reset, updating the headset's saved placement and active overlay. |
| Return Control Bar, when detached | Recovery button absent | Report the actual detached state and provide the same recovery action remotely. |
| Control Bar detach/return icon | Absent in every reviewed PC module page | Expose the same stateful action, operating the **headset** Control Bar. The desktop embed can remain in its tab rather than spawning a second PC window. |
| Settings → Exit FrameWork | Hidden intentionally; PC bridge and desktop RPC also reject it | Record as an explicit exception or add a separately designed, confirmed “Exit FrameWork on Frame” command. Simply revealing the existing button would fail. PC application exit is a different action. |

Dock/Detach itself **is already present on the PC**: it falls back to `set_panel_attachment` and the state's `panel_attachment` object. NavBar Side, Icon Size, Clock Size, Battery Size, module/item switches, consolidation and the shared Frame backup controls are also present. They should not be reimplemented as missing features.

Source locations: `modules/dock_folders/main_ui.js` around 1459–1513 and 3156–3226; `native/panel.html` around 80–138; `framework/server.py` around 591–604; `pc/framework_gui.py` around 761–784; `framework/desktop_rpc.py` around 55–56.

## Visual differences

| Surface | Frame wrapper | PC wrapper | Matching direction |
|---|---|---|---|
| Panel and Control Bar cards | 18 px rounded corners; borders removed | Square corners; shared 1 px theme border remains | Use the Frame card shape and border treatment inside Frame Controls. |
| Clock and battery corner tabs | Native wrapper removes the tab border | PC retains the shared colored tab outlines | Match the Frame's border treatment. Both already use the same tab geometry, sizes, theme and battery artwork. |
| Content/navigation top spacing | 16/14 px when bar is attached to panel; 40/40 px when detached or without bar | Fixed 18/18 px | Use shared spacing rules with explicit allowances for the actual desktop input surface. The reference images use the live detached-bar state. |
| Navigation bottom spacing | 56 px to clear native resize handle | Shared default 10 px | A desktop does not need an invisible VR handle's clearance; preserve the Frame's visual balance without adding a nonfunctional grip. |
| Control Bar top spacing | 24 px for native move grip | 7 px shared default | Reflect the Frame card design; adapt handle clearance to the desktop host deliberately. |
| Move/resize handles | Panel/bar grips, resize corner and detached-bar width handle | None in the embed | These manipulate VR surfaces. Provide equivalent headset settings/recovery actions; retain normal desktop-window resizing for the PC host. |
| Text scale | Native helper applies saved zoom; Medium is 0.81 | No matching native zoom handling in PC wrapper | First expose the headset setting correctly. If the PC preview is intended to mirror scale, apply an explicitly separate preview scale without changing the headset on PC window resize. |

Buttons, glyphs, palette, app density rules, card contents, collapsible module sections, separators and modal builders otherwise come from the same script. At the same captured state, the six non-Settings module pages had the same button inventory apart from the missing native Control Bar return icon. This does not prove all live actions or assets render identically.

Source locations: `native/panel.html` lines 7–74 versus `pc/frame_panel.html` lines 7–13; `modules/dock_folders/main_ui.js` around 1404–1450.

## State and asset differences

| Priority | Difference and evidence | Required update |
|---|---|---|
| P1 | **Headset changes do not automatically refresh the embedded PC snapshot.** Frame `publish()` pushes state into the dashboard/native panel. PC's regular `desktop_status` poll updates its outer window's config/theme/battery but `_theme_finished()` never calls the embedded page's `receiveState()`. The page gets full state on opening, explicit Refresh or relevant PC action replies. Status cards can keep polling while module switches, theme/layout, icons and dock state remain old. | Feed changed Frame state into the open embedded page using a bounded change/version mechanism, including candidates/running state and native placement. Preserve focused edits and drafts. Refresh on tab activation/reconnect and show unavailable state when disconnected. |
| P1 | **Native panel state is incomplete on PC.** `get_state` returns only attachment `available`/`attached`; it omits zoom, bar detached/dock/width and other placement details that native `setState()` receives. | Add a read-only panel-state representation and constrained commands for missing native actions. Retain the existing shared UI rather than designing a second Settings page. |
| P1 | **Running-overlay thumbnail URLs are not portable.** The live state contains `/overlays/thumbnail?key=…` for KnockThru, Frame Perf and aux Shortcuts. The native path converts these to bounded image data in `OverlayWorker.native_state()`. PC receives raw `get_state`; its file-based page resolves those URLs against the PC, not the Frame's Steam origin. Saved custom icons and launch-program data images use different paths and may already work. | Transport bounded thumbnail image data or cache it through the SSH bridge, reusing the native conversion/provider. Verify folders and Add App choices with real running-overlay icons. |
| P1 | **Splash preview relies on a matching PC copy.** Frame can load its `file://` PNG directly. PC `_local_splash_previews()` rewrites a URL only if a same-named, same-sized local PNG exists. Otherwise the Frame-local URL remains unusable on the PC. Today's `HL.png` does have a matching PC file, so this is an uncovered case rather than a demonstrated failure of that image. | Fetch/cache the selected valid Frame PNG through SSH when needed, and render an explicit preview error rather than removing the failed image silently. Validate content identity instead of filename/size alone. |
| P2 | **Opening the PC splash section can upload files.** `_finished()` handles `splash_status` by copying up to eight missing PC PNGs and then requerying. The Frame's own status read has no analogous PC upload. Names/sizes are remembered before copy success. | Make PC import a visible action with source, progress, error and retry. Treat the Frame's catalog/selection as authoritative; browsing should not silently add PC files. |
| P2 | **Video preview has a desktop-only copy/cache path.** Frame previews locally; PC downloads eligible Frame WebMs into its preview cache, or uses an HTTPS preview. The cache is keyed by remote path and reused without a freshness check. | Keep this necessary adaptation, with clear preparing/error states and source-change invalidation. Selection remains the Frame's Steam setting. No second PC startup-video configuration is needed. |
| P2 | **Collapse preferences are local to each renderer.** Card-collapse and closed-module choices use browser `localStorage`, not the Frame layout configuration. They can differ even when all module settings match. | Preserve as explicit per-device presentation preferences, or move them to Frame-owned config if synchronized presentation is desired. Do not mistake them for missing modules. |
| P2 | **Clock uses the rendering device's local time zone/locale.** Steam's 12/24-hour choice comes from Frame status, but `clockText()` uses local `new Date().toLocaleTimeString()`. A PC in another time zone can display another time. | If this is a mirror of Frame status, supply Frame time-zone/clock information and format it consistently. Current reference captures were made on the same PC and do not test a time-zone mismatch. |

Sources: `framework/server.py` around 163–166 and 274–279; `framework/overlay.py` around 272–324; `pc/framework_gui.py` around 808–905, 912–964, 1942–2057 and 3311–3365; `modules/dock_folders/main_ui.js` around 481–487, 765–775, 1422–1426 and 2913–2933.

## What already matches

- Apps/folders, Cooling profiles/editor, Diagnostics cards, Devices, Customization (themes, startup video controls, splash pickers, passthrough and Chaperone), Tweaks and the shared Settings sections use the same builders and Frame RPC providers.
- The same native-style octagonal icons, save/preview/remove actions, confirmation patterns, theme colors, Control Bar clock/battery artwork and section order are present where the PC wrapper does not suppress a feature.
- Icon/Clock/Battery Size, NavBar Side, per-module/per-bar-item switches, app consolidation and migrated-tool hiding write the same Frame settings.
- Frame Controls' Backup section operates on **Frame** backups on either device. The outer PC Settings page additionally offers combined PC/Frame ZIP backup. That is a separate desktop capability, not a replacement for the shared Frame section.
- Ordinary keyboard/mouse input, desktop window chrome, SSH transport, a local media cache and an outer connection/Refresh control are appropriate desktop adaptations. Their presence does not require changing the Frame design.

## Recommended implementation order

1. **Keep the Frame authoritative:** expose complete panel state and bounded remote native actions; refresh the embedded page from Frame changes and reconnects. Add the missing Settings rows and Control Bar detach/return/recovery controls through that bridge.
2. **Make assets portable:** correct running-overlay thumbnails and Frame-only splash previews. Keep imports explicit and make media caches report failures and refresh stale content.
3. **Match appearance:** share card/tab styling and spacing tokens from the Frame wrapper; retain only deliberate desktop-specific input/window allowances. Check narrow/wide views and saved text sizes.
4. **Verify parity:** edit each setting on the Frame and observe the PC update, then edit on PC and observe the Frame update. Include detached/returned bar, all text sizes/gaps/width modes, real app icons, Frame-only PNGs, custom movie preview, reconnect and mixed-version capability behavior. Record a decision for remote Exit and local collapse/time preferences.

No interface implementation changes were made in this review. The isolated renderer produced seven paired module comparisons and narrow Settings references; it does not replace the bidirectional device/GUI acceptance above.
