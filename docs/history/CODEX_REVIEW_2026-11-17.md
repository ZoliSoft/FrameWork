# Screens review and continuation — November 17

**Latest:** revision 8 and a reversible exact-build compositor pool workaround
are installed after two further Dashboard-transition cores confirmed the same
exhausted pool. [Current receipt, validation and rollback](MULTI_MONITOR_DASHBOARD_2026-11-17.md).

**Follow-up:** revision 7 is now installed. Offline analysis of both compositor
cores confirms descriptor-pool exhaustion and invalid null descriptor writes;
see [the diagnosis and installation receipt](MULTI_MONITOR_DESCRIPTOR_CRASH_2026-11-17.md).
The review below records the earlier state before installation and that analysis.

Reviewed the uncommitted Screens increment against commit `e620533`, including
the PC helper and controls, Frame bridge, Panel/Bracer integration, installers,
tests and milestone/crash notes. Existing changes and saved user state were
preserved. `HANDOFF_CLAUDE.md` describes November 8 work and is not the current
handoff; the November 17 interaction/crash receipts describe the latest changes.

The immediate priority is Screens stability. The later crash capture in
`/tmp/framework-screens-crash-20261117-b` was newer than the written receipt and
shows that the compositor crash remains unresolved after revision 6. The updated
[crash receipt](MULTI_MONITOR_CRASH_2026-11-17.md) separates those failures from
the earlier floor-mesh assertion and the fixed teardown bug.

## Implemented continuation

Revision 7 prevents Vulkan initialization, Vulkan texture publication and raw
fallback uploads after the event loop processes Quit. All three decisions use
the same mutex as the event loop. GPU waits remain outside that mutex, and the
existing overlay/OpenVR/device destruction order is preserved.

Added a deterministic fake-driver regression for the real Vulkan uploader:
submit successfully, block the next GPU copy, process Quit under the VR mutex,
finish the copy, and verify no second texture is published. The test also checks
descriptor lifetime and device ownership. It needs no SteamVR or real GPU.

## Validation and limits

- Baseline: 394 Python tests passed, with 8 optional native tests skipped; all 7
  JavaScript test files passed; `git diff --check` passed.
- The original 20 Screens checks, with the optional native tests enabled, passed
  using a fake OpenVR library, a private test bus and fake PipeWire frames. Local
  sockets require running these integration tests outside the restricted sandbox.
- The new Vulkan uploader regression passes. Unlike the existing integration
  suite, it exercises successful Vulkan initialization and texture submission.
  Removing the quit check makes that same regression fail on the late submission.
- Final checks: 395 Python tests, with 9 optional native tests skipped, and all
  21 Screens checks with native integration enabled passed. The native helper
  rebuilt successfully and `git diff --check` remained clean.
- The native helper builds with `/tmp/framework-openvr-sdk` headers and the
  installed SteamVR library. The candidate lives at
  `/tmp/framework_screens-codex-review`; it has not been launched or registered.

No services were restarted, installed helpers replaced, SteamVR settings changed,
release published, or new live OpenVR connection opened during this review.

## Next work

The 12:10 NVIDIA/compositor failure needs controlled hardware investigation.
The current evidence does not identify which Vulkan operation failed inside
SteamVR. Capture a fresh session's helper status and compositor/client logs with
the candidate loaded after a normal SteamVR shutdown. Compare the original
single-monitor case with physical-plus-virtual capture before adding features.
Do not claim that floor reflections or the Quit guard fix this crash.

The helper can also keep submitting after an unexpected compositor death without
a Quit event; the later capture demonstrates this condition. Runtime-loss handling
must preserve the single held OpenVR connection and avoid reconnecting or killing
the helper mid-session.

Headset acceptance of the laser/handles/locks, multiple virtual-output restoration,
game performance and M1/M2/M3 lifecycle gates remains open. Desktop input, named
layouts, DMA-BUF delivery and cross-runtime Panel docking remain future work.
