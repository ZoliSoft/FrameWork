# Monitors revision 9 installation receipt

Installed November 17, 2026 (activation 2026-11-18 01:11:18 UTC).

- PC helper: `~/.local/share/framework-pc/native/framework_screens`, revision 9.
  SHA-256: `8b4b456afd19b585c6adc52602f25483f5e0d9e109a054960b8bc0c1ad017017`.
  Companion, GUI, shared page, controls and docking validation files match this checkout.
  Both PC services were restarted and are active. PC SteamVR was stopped throughout installation.
- Frame release: `~/.local/share/framework/releases/v1.0.22-monitors-20261118010403-665304`.
  Native SHA-256: `67e003b78de74a228a30f383fd27c006a9b314d4cdd8ce28c31e073d615a5f25`.
  Built on the headset; payload hashes, native architecture, module registration and
  authenticated PC controls checked before/after activation. Service and new native
  process are active; main/bar runtime injection is verified.
- Previous Frame release retained: `v1.0.22-floor-20261117113700`.
- SteamVR descriptor patch remains installed, verified read-only:
  `e16e01eefa44ed709a00aaf1617538f595def0d1805d9674349c9c380dd1e813`.

Validation: full Python suite **411 tests successful, including 13 optional native skips**;
separate Screens suite **25 passed** with fake OpenVR/portal/PipeWire services;
all **7 JavaScript test files passed**. Final button ownership/release cleanup
passed its focused native test. Both native helpers build; whitespace checks pass.
Sandbox thread wake-up restrictions required running asynchronous/socket tests
outside the sandbox. No live PC OpenVR diagnostic client was opened.

The installed desktop advertises ScreenCast version 6, virtual source support,
and RemoteDesktop version 2 with pointer support. The first combined capture/input
session needs pointer approval in its sharing dialog. Start PC SteamVR normally
to load revision 9. Test clicks/dragging, joystick scroll, dynamic virtual outputs,
curvature, both docking sides/bar positions and recenter recovery in the headset.
These new interactions and their performance have not yet been visually accepted.
See [usage and implementation](MULTI_MONITOR_INTERACTION.md).
