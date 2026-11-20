# Passthrough transition crash — November 16

The user reported a PC SteamVR crash when enabling passthrough after viewing
Framework monitors. Logs were preserved before another launch could overwrite
them, in `/tmp/framework-screens-crash-20261116-230957` on the PC. The system also
retains the vrcompositor core dump; `coredumpctl info vrcompositor` identified
PID 1337125, RenderThread TID 1337229, SIGABRT at 23:06:12 Pacific.

The saved PC timeline is:

- 23:06:12.081298: VR Link reports `client room view enabled`.
- 23:06:12.456963: vrcompositor aborts on `Vulkan transfer ring buffer overflow;
  transfer size 2315040!`, at `vulkanrenderer.cpp:5777`.
- 23:06:12.879579: vrserver records the compositor disconnecting.
- 23:06:12.879788: VR Link calls `DestroyAllSwapTextureSets()` after that disconnect.

The preserved helper client log contains no helper disconnect preceding this
assertion. Thus this incident is not evidence that a short-lived Framework probe
or helper shutdown initiated swap-texture teardown. The failed process is the
PC compositor. That observation does not rule out overlay input or texture work
contributing to the transition that reached the failure.

The assertion and exact transfer size match reports in
[SteamVR-for-Linux issue 1006](https://github.com/ValveSoftware/SteamVR-for-Linux/issues/1006),
including NVIDIA reports with no overlays running. A contributor's analysis there
associates the overflow with floor-mesh uploads. This is consistent with the saved
backtrace, but is not an independently established root cause for this session.
No SteamVR binary patch, branch switch or room/passthrough setting was applied.

The next Screens revision reduces its input targets to explicit handles and caches
unchanged control geometry/curvature updates. These are interaction improvements,
not a proven compositor-crash fix. Hardware comparison and the upstream issue
remain open. No crash reproduction was triggered automatically during development.
