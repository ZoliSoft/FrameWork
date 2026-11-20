# Bracer fit, two arms and monitor rate budgets — November 19, 2026

## Bracers

Frame Controls → Bracer selects the primary or secondary apparatus. Each has its own enable switch, hand, Framework launcher switch, modules, fit, button positions and module-panel settings. The second apparatus defaults off, on the right arm, without a Framework launcher. Changing one hand assigns the other apparatus to the opposite hand. Either or both arms may have the Framework launcher; without it, that arm's enabled module buttons remain available directly.

The apparatus is a transparent, eight-sided cylinder. Every face is a rail. Fit adjusts length (12–60 cm), radius (3–12 cm), uniform scale (0.5–2), translation, rotation and shell opacity. Panel dimensions remain separate. These transforms apply to rendered buttons, touch tests, laser surfaces and landing previews through the same native cuff geometry. The PC preview includes the controller reference so translations remain visible.

The Buttons section unfolds all eight faces for free placement. Drag any enabled button, including Framework, or select its face and precise along/across position. Green marks a valid landing; red marks occupied space and releasing there preserves the original placement. Positions clamp to the available face surface. Button overlap checks also run on the Frame before settings are accepted. Fit changes rescale explicit positions and reject overlaps instead of silently stacking controls.

In VR, unlock the apparatus, then hold the other controller's tip on a button, or press and drag it with the laser. A landing overlay shows the proposed face/position and collision validity. The apparatus handle moves the whole cuff; the Fit section provides the full stretch, scale and pose controls. Tracking loss clears the candidate. Only the nearest touch target activates, avoiding adjacent buttons receiving the same touch.

Both apparatuses share the existing OpenVR connection. The second module page is lazy and is released shortly after disabling that apparatus. No additional OpenVR client is created. The PC controls and VR representation remain in separate, resizable areas.

## Independent monitor frame rates

Settings → PC Companion → Monitors and the shared Monitors module offer per-monitor requested FPS and primary-monitor selection. Requests support 1–144 FPS; the GUI offers common rates including 72, 90, 120 and 144. Zero means inherit the workspace default. Increasing the request dynamically renegotiates PipeWire capture and upload pacing without restarting/reconnecting the monitor helper. The previous startup ceiling of 60 FPS is removed.

The effective cap is bounded by the current headset refresh, the local work budget, the secondary-display limit and degraded-connection protection. A source/portal can still negotiate a lower rate. Controls report requested FPS, allocated cap, negotiated source FPS and observed upload FPS separately. These are not a promise of delivered headset FPS. A 120 FPS game needs a 120 FPS source, capture path, headset/compositor and encoded stream; raising capture alone cannot eliminate encoder or network latency.

The primary monitor gets priority. Secondary displays default to at most 30 FPS when fresh measured transport is available; their shared limit is configurable from the GUI. Until capacity is available, secondaries are capped at 15 FPS. A degraded active connection reduces primary capture to at most 60 FPS and secondary capture to at most 10 FPS. The local budget can reduce rates further or pause a source if no capacity remains. Hiding a display releases its rate allocation.

## Two different budgets

The existing path is PipeWire raw pixels → PC memory copies → Vulkan/OpenVR overlays → SteamVR's composed, encoded headset stream. Each virtual monitor is not a separate raw video stream sent over Wi-Fi. Network use depends on the composed scene, motion, codec, encoder settings and visibility. Raw pixel counts cannot be converted to compressed network Mbps.

1. **Local capture/upload work:** a provisional default budget of 800 million source pixels per second, prioritizing the primary and fairly reducing secondaries. This conservative policy is configurable in the private control API (100–2000 MP/s); it is not a benchmarked hardware maximum. The current SHM/CPU copy path remains; DMA-BUF optimization is separate work.
2. **Encoded transport:** read Steam's `/driver_vrlink/network_tested_bandwidth` through its existing local settings page. While monitors and an active PC link are present, the helper uses its existing VR settings connection to keep Steam's target bandwidth at most 80% of that measured ceiling, preserving a lower manual preference. Degraded transport reduces that ceiling further. With an active stream but no measurement, Steam automatic bandwidth is used temporarily. Original preferences are restored when monitoring stops or SteamVR exits normally; external target changes are preserved. Driver readback failure triggers conservative display rates.

No independent throughput test or new OpenVR background client is launched. Measurements expire after 15 seconds; the companion polls the existing property at most every five seconds. Disabling Monitors stops that polling. Driver settings apply to the shared encoded Steam stream, including other scene content.

Multi-Link uses Steam's own measured result for the active session. It receives **no multiplier based on link count**, and individual PHY speeds are never summed. Additional links can provide redundancy or higher capacity depending on the driver's behavior and the actual paths. Higher measured capacity increases the permitted encoder ceiling; it does not remove capture, memory, compositor or decoder limits. A poor redundant link does not lower rates when another path remains healthy.

## Capacity examples

These calculations describe source pixel work at the requested caps, not Wi-Fi throughput or measured delivered performance:

| Configuration | Pixel work | Default local policy |
|---|---:|---|
| One 3440×1440 at 120 FPS | 594.432 MP/s | Fits, subject to source and headset rate |
| One 3440×1440 at 144 FPS | 713.318 MP/s | Fits; 144 requires headset support |
| One 2560×1440 at 120 + six 1920×1080 at 15 FPS | 628.992 MP/s | Fits |
| One 2560×1440 at 120 + six 1920×1080 at 30 FPS | 815.616 MP/s | Secondaries reduce to 28 FPS each |
| The same seven monitors all at 60 FPS | 967.680 MP/s | Secondary cap/work budget reduce rates |

One 3440×1440 BGRA frame is 19,814,400 bytes; 120 FPS is about 2.38 GB/s per full-frame memory pass. Additional copies/uploads add traffic; damage-based capture can reduce it. This is local data movement, not wireless traffic.

Current structural limits remain eight simultaneous displays, 32 saved layouts/entries, at most 8192×4320 dimensions and 16,777,216 pixels per source. The pixel limit also applies when both dimensions individually fit. Neither eight sources nor 144 FPS on a selector guarantees all can run at that rate simultaneously.

## Verification and remaining hardware acceptance

Tests exercise both native bracer instances without initializing OpenVR, unique overlay keys, all eight faces, transformed touch coordinates, independent arm persistence, free-placement previews and overlap rejection. Monitor fixtures use fake PipeWire/OpenVR/Vulkan and verify live 30→120→144 changes, source renegotiation, secondary caps, headset-rate changes and one retained OpenVR connection. Budget tests cover stale/invalid samples, Multi-Link, degraded paths, shared-work priority and restoration/readback of Steam settings. Offscreen Qt checks cover wide/narrow layouts and separated previews.

There was no active PC streaming session during inspection (Frame's streaming store reported zero active links). Consequently no measured Mbps ceiling, stable 120 FPS claim, seven-monitor capacity claim or latency improvement is asserted for this hardware. To establish these, start a real stream and compare source/upload rates, Steam's measured capacity and SteamVR frame timings with a single ultrawide, then add secondary displays. Valve documents the available [performance overlay and recording tools](https://partner.steamgames.com/doc/steamhardware/steamframe/debugging). Physical arm fitting, touch interaction and controller drag acceptance also remain headset checks.

The installed Frame SDK retains the old RoomSetupFinished name for OpenVR event 807. The native overlay accepts that event by its stable numeric ID, also compatible with newer SDKs that call it RoomSetupCommitted.

Final validation: the 470-test Python suite passed with 19 opt-in native lifecycle checks skipped there. All 38 monitor tests, including those opt-in checks, then passed using the rebuilt isolated helper. All seven JavaScript test files passed. Both the PC helper and the Frame's ARM64 overlay compiled successfully; `git diff --check` passed. The offscreen Qt run reported no horizontal document overflow at wide and narrow sizes.

## Installed state

The PC companion and GUI services were restarted successfully. Eight installed application/helper files match their source/build hashes, the authenticated local control API responds, and the GUI startup journal contains no Traceback, Uncaught or FATAL entry. DP-3 (`monitor-0`) is saved as primary with an individual 120 FPS request; the workspace default remains 30 FPS. The monitor helper was not running and was not launched by installation or verification.

The Frame's `current` symlink selects `v1.0.22-bracer-20261119-165713`. All 13 deployed source/header/binary hashes match its receipt at `~/.local/share/framework/bracer-update-20261119.json`. Its existing daemon and overlay remain active in the user's VR session. The transient user unit `framework-bracer-update-20261119-165713.service` waits for normal `vrserver` exit before restarting FrameWork; reboot also selects the update. Older releases remain available. The previous companion-only activation job was superseded. Live bracer controls appear after that activation boundary.
