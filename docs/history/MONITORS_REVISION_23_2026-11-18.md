# Monitors revision 23

## Crash evidence and mitigation

The three November 18 compositor aborts at 22:44:20, 22:46:03 and 22:48:20 PST have the same `Vulkan transfer ring buffer overflow; transfer size 2315040` assertion at `vulkanrenderer.cpp:5777`. This is a separate failure from the descriptor-pool exhaustion addressed previously. The installed descriptor-pool-patched compositor remains unchanged by revision 23.

Offline inspection of compositor core 458701 / RenderThread 458821 confirms a 268,435,456-byte transfer ring with its cursor at 267,899,796. Only 535,660 bytes remain before its end, while the failing upload requests 2,315,040 bytes, exceeding the boundary by 1,779,380 bytes. The checked allocator call site compares the new cursor against `0x0fffffff` and enters its fatal path without wrapping. `tools/screens_transfer_evidence.gdb` reproduces these measurements from the saved core, checks the supported compositor binary hash and instruction bytes, and never runs the process.

The request size and allocator failure match the dashboard floor-mesh upload documented in [Valve's SteamVR-for-Linux issue 1006](https://github.com/ValveSoftware/SteamVR-for-Linux/issues/1006). The mitigation is `dashboard.enableLTCReflections=false`. This turns off dashboard floor reflections; monitor resolution and frame-rate settings are preserved.

The monitor helper now reads, disables when necessary, and verifies that setting through its **existing** OpenVR connection before capture or texture submission. Resuming desktop sharing verifies it again. If the setting cannot be verified, capture stays stopped with a descriptive error. Status exposes `compositor_guard` with its active state, whether the last application changed the setting, and the settings API error. No temporary settings client is launched and no live settings file is edited. The saved SteamVR settings did not contain the dashboard override during this investigation.

A separate earlier NVIDIA Xid 32 at 21:45:34 does not share these three abort timestamps. The transfer-ring evidence establishes the cause of these compositor aborts; it does not establish that every NVIDIA fault has been resolved. Once the compositor has aborted, a normal SteamVR quit/start is needed to recover the session and load the new helper.

## Placement and desktop input

- Push/pull follows controller displacement along the world-space grab direction, with a reach-dependent gain of 4–10 (6 at a typical 1.5 m reach). Wrist motion alone no longer moves the screen around an offset grab ray. Grip rotation remains available. Joystick depth movement is faster, and clamped placement synchronizes its anchor so reversing direction responds immediately.
- One desktop-wide laser owner selects mouse motion, clicks and joystick scrolling. SteamVR's primary dashboard laser selects the hand; passive rays from the other hand cannot steal it. An explicit click can select a hand while SteamVR's primary-device report catches up. A drag holds its original controller until release, including across changes of the primary laser.
- Hit testing and desktop coordinates use the selected controller, independently of the other hand's ray or handle hover. Losing idle tracking clears ownership; existing held-button release safeguards remain.
- Joystick/trackpad scrolling uses the active laser's controller, a 0.12 dead zone and proportional speed up to 1,100 logical pixels/second. It requires an active laser aimed at a monitor. Each scroll first places the cursor at the laser point, so physical mouse movement cannot redirect the scroll into a different window. Native scroll events preserve their scroll payload while the hit coordinates are updated separately.
- Existing physical-mouse handoff remains in place. The input status reports the selected laser device and joystick-scrolling support.

## Validation and installation

- Python: 449 tests across 38 isolated files, zero failed files. The native monitor suite includes 35 tests.
- JavaScript: all seven test files passed.
- The exact three-monitor fixture uses one physical and two virtual 3440×1440 streams, then performs five pause/resume cycles. It checks one shared Vulkan device, one OpenVR initialization, and application of the reflection guard before the first texture submission.
- Native tests cover the reflection setting's read, write, readback and ignored-write failures; exclusive laser ownership; deferred ownership changes through drag; scroll coordinates; and placement independence from frame subdivision and wrist rotation.
- Final targeted desktop, three-ultrawide and compositor-guard tests passed against the rebuilt candidate. `git diff --check` passed.
- Tested revision 23 helper SHA256: `1893bb4e586116f427d6116099108f4b9c3de9ac2b1f50e2e70fac2bb70b4bc4`.
- Installed helper checksum matches the tested candidate. Receipt: `/tmp/framework-monitors-r23-pc-installed.json`. The final read-only status check reported `not-running`; no helper or SteamVR session was started or stopped by this installation.
- Prior revision 22 helper SHA256: `50d3b0b115e994da94a55633d813a6889fceb3c203dd9c84fddee453ef3b4758`; backup: `/tmp/framework_screens-before-r23`.

Tests use fake OpenVR interfaces and portal streams, never another live PC OpenVR client. The three-ultrawide test verifies application behavior under that workload, not the real SteamVR compositor or GPU. In-headset confirmation remains required after the user's normal SteamVR restart. Installation replaces the helper atomically without restarting SteamVR, its live helper, the PC companion, or headset services. The existing headset revision 22 remains compatible; this revision changes only the PC native helper's behavior.
