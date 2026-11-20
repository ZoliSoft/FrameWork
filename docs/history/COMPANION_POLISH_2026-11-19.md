# Companion interface and startup reliability — November 19, 2026

## Changes

- Startup SSH failures report inline status. Only explicit Install/Update actions open the installer.
- Frame Controls has Panel and Bracer tabs. The primary area holds their controls; a resizable right-hand area holds the interactive VR representation. The old Monitors tab is removed.
- Settings has FrameWork and PC Companion sections. FrameWork renders the same complete Settings module as the headset, including General, Panel, Buttons, Bracer and System. Tweaks has a top-level desktop tab. System also exposes the existing confirmed Exit on Frame action, with wording that distinguishes the headset service from the PC app.
- Cooling's Dashboard widget uses a themed dropdown for all built-in profiles (including Full), an unsaved custom curve and named saved profiles. Refreshing readings does not write a fan profile. Unavailable/disabled module controls cannot send changes, and stale readings are cleared.
- Preview responses and changes synchronize across both areas. Hidden previews stop their page polling. Closing the companion disposes both views.

## Fully disabling Monitors

Settings → FrameWork → General → Monitors is shared by the PC app and Frame app:

1. Turn off Frame Integration to disable the Frame module, docking/tracking requests, and its physical-controller input subscription. The disabled input relay wakes once a second instead of 60 times a second.
2. Turn off PC Capture Service to persist `screens.json.enabled=false`, preserving monitor selection, layout and virtual-display count. The PC's direct switch under Settings → PC Companion → Monitors works without SSH/the Frame. Frame settings can reach this endpoint even while its own Monitors module is disabled.
3. A running helper observes disabled settings within 500 ms. Its existing logic deactivates PipeWire streams, stops frame copies/uploads and hides monitor/chrome surfaces. The update also prevents adopting/creating additional virtual captures while disabled.
4. Quit SteamVR normally to release retained OpenVR/Vulkan/portal resources. This deliberately preserves the established lifetime safeguards documented in the compositor crash investigations. Next session, a disabled helper returns before OpenVR initialization, Vulkan/capture setup or portal requests. The SteamVR autolaunch entry may still invoke this short-lived configuration check; no resident monitor helper remains.

This switch is independent of the PC capture-recovery service and other FrameWork modules. It does not disable Steam's own streamed desktop or passthrough.

### Expected resource benefit

The benefit is largest with active high-resolution monitors. It removes monitor capture, frame copies, Vulkan uploads, chrome rendering and related tracking/input work. It does not establish a universal FPS, CPU percentage, watts or battery-life gain: those need a controlled active-VR comparison on this hardware.

For scale, one 3440×1440 RGBA frame is 19,814,400 bytes (18.90 MiB). At 30 FPS, that is about **567 MiB/s per monitor**, or **1.66 GiB/s for three**, of raw pixel data for each full-frame pass. This is arithmetic for the configured resolution/rate, not measured bandwidth, an allocation total, or network traffic; extra copies can increase traffic and damage-based capture can reduce it. Persistent textures and capture buffers are released after normal SteamVR exit. With no running monitor helper, PC-side savings are already near zero; disabling Frame integration still removes its polling/input work.

An acceptance comparison should hold scene, monitor count/resolution/FPS, refresh rate and streaming settings fixed; compare helper CPU/RSS, GPU memory, SteamVR frame timings and Frame power over matching intervals. No active-session performance percentage is claimed by this change.

## Knocks and first-boot passthrough

A live Frame SSH inspection found FrameWork starting at 11:41:36 and Controls starting at 11:42:04. `CHECK_SECONDS=3` was overwritten by the calibration-check duration of 30 seconds. These constants are now separate: helper lifecycle polling is three seconds, calibration checking remains 30 seconds.

The pose sampler previously accepted only `UserInteraction`; it now also accepts `UserInteraction_Timeout`, which [Valve's OpenVR header](https://github.com/ValveSoftware/openvr/blob/master/headers/openvr.h) explicitly includes in the in-use states. Activity/controller discovery updates every 100 ms instead of once a second. Gesture sampling uses driver-space poses rather than a standing/playspace transform; invalid poses are still rejected. This removes a dependency on room setup/recentering, but cannot manufacture poses when physical tracking is lost.

Each helper start clears the previous runtime's Room View/scene state. An unconfirmed passthrough command retries the same desired state once, accommodating a system-layer mailbox that is not ready at startup. A sent-but-unconfirmed command is never followed by Steam's toggle button, preserving protection against turning passthrough straight back off.

Physical cold-boot knocks, outside-boundary startup and tracking-loss recovery still need headset acceptance. Detector recordings and native compilation validate the software paths, not the wear sensor or live camera behavior.

## Validation

Regression coverage includes offline startup without installer, saved-profile selection without writes on refresh, independent helper/calibration timing, idempotent startup passthrough retry, monitor master-switch validation/persistence, Frame RPC access while the module is off, and separated Bracer controls/previews.

An offscreen Qt WebEngine run rendered Panel, Bracer, Settings, Tweaks and an 880-pixel window. All inspected documents reported no horizontal overflow. The Bracer stage appeared only in the right-hand preview; the left-hand Bracer area retained its settings. Screenshots and the JSON receipt are under `/tmp/framework-ui-*.png` and `/tmp/framework-ui-smoke-20261119.json` in the development session.

Final checks passed: 210 Python tests across Controls (26), PC companion/API (44), core/Frame RPC (53), PC GUI (33), native monitor/helper fixtures (37), native gestures/recordings (6), PC installation (1), and deployment (10). All seven JavaScript test files passed. The monitor helper was rebuilt and tested through the isolated fixture binary; no real monitor helper was launched by validation. Python compilation, native input syntax checking and `git diff --check` passed.

## Deployment

The PC installer ran successfully; both `framework-pc.service` and `framework-pc-gui.service` are active. Installed file hashes match `/tmp/framework-pc-installed-20261119.json`. The authenticated local `/screens/service` endpoint answered with the user's existing switch still enabled and no running monitor helper. The current GUI service invocation had zero Traceback/Uncaught/FATAL entries.

On the Frame, the existing release was copied to `v1.0.22-companion-20261119-133320`, updated files were applied, and `framework_input` was compiled natively for its aarch64 runtime. Installed hashes match `~/.local/share/framework/companion-update-20261119.json`. The previous release remains available. The `current` symlink selects the new source for the next FrameWork start; the current daemon and input helper remain running their previous code during the active VR session. The transient user unit `framework-companion-update-20261119.service` waits for `vrserver` to exit before restarting FrameWork. A reboot also loads the selected release. No active VR process was stopped during installation.
