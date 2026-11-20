# Dashboard transition crash: revision 8 and compositor workaround

**Installed:** Screens revision 8 and the exact-build compositor pool workaround.
SteamVR was stopped during installation and remains stopped for the next normal
start. The PC companion was restarted to load its corrected monitor controls;
the PC GUI remains active.

The user confirmed that revision 7 no longer crashes during locking/unlocking or
resizing, but opening the Steam Dashboard and returning to the monitors still
crashes SteamVR consistently.

## New evidence

Logs and settings were preserved in
`/tmp/framework-screens-crash-20261117-dashboard` before any update.
Both new compositor cores independently reproduce the earlier diagnosis:

| Crash time | Compositor PID | Descriptor slots occupied | Allocation output | Null writes |
| --- | --- | --- | --- | --- |
| 14:50:35 | 2007526 | 200 / 200 | `0x0` | 10 / 10 |
| 14:52:31 | 2009218 | 200 / 200 | `0x0` | 10 / 10 |

The [read-only GDB evidence reader](../../tools/screens_crash_evidence.gdb) checked
both cores against the unmodified binary. Reports are saved as
`evidence-2007526.txt` and `evidence-2009218.txt` in that directory. Thus these
Dashboard crashes and the earlier NVIDIA compositor crashes share a demonstrated
failure, rather than two unrelated signatures.

The helper's subsequent 14:51:08 crash (PID 2007697) is inside `vrclient.so` during
`VR_ShutdownInternal`, after the first compositor crash. Its backtrace is also
preserved. Increasing the compositor pool addresses the initiating failure; the
helper changes alone cannot repair SteamVR's invalid null descriptor update.

## Compositor workaround

[SteamVR-for-Linux issue 1067](https://github.com/ValveSoftware/SteamVR-for-Linux/issues/1067)
describes a capacity workaround for this exact SteamVR 2.19.3 build. The local
[patch/restore tool](../../tools/steamvr_descriptor_pool.py) prepares only its five
pool-size constant edits: 200 → 10,000 sets, with the four descriptor budgets
increased by the same factor. It preserves all code paths and other settings.

The tool checks the entire original binary and every edited instruction, then
verifies the entire result against the upstream patched checksum:

- Original: `b3747b541c86f683286f13fcce9ed7761e0258ecef3827c5ce915167226947fe`
- Patched: `e16e01eefa44ed709a00aaf1617538f595def0d1805d9674349c9c380dd1e813`

It refuses an unknown build, a modified original backup, a symbolic-link target
or any mutation while SteamVR/Screens is running. Apply and restore use atomic
file replacement and retain the executable mode. The original is saved once as
`bin/linux64/vrcompositor.framework-descriptors.original` beside the compositor.

```sh
python3 tools/steamvr_descriptor_pool.py check
# Quit SteamVR normally before apply or restore.
python3 tools/steamvr_descriptor_pool.py apply
python3 tools/steamvr_descriptor_pool.py restore
```

Steam's file verification also restores Valve's original binary. Steam updates
may replace the workaround; the tool deliberately refuses to patch a different
build. This is a capacity workaround, not a fix to Valve's allocation error path
or proof that no longer-term resource problem exists.

## Screens revision 8

- Release Screens' shared laser before hiding Dashboard-suppressed monitors.
- Suspend arrangement and hide handles while the Dashboard is open, including
  for pinned monitors whose desktop pictures remain visible.
- Recheck whether a monitor is wanted under the OpenVR mutex before Vulkan
  initialization, Vulkan publication or raw fallback. Discard a GPU copy that
  finishes after hiding. Treat that as a deferred frame, preserving the Vulkan
  path when capture resumes.
- Setting `monitor-0`'s individual pin no longer changes the global pin default
  and inadvertently keeps the other monitors visible during the Dashboard.

Tests exercise Dashboard hide/resume on one held fake OpenVR connection,
per-monitor pin isolation, pinned-picture passivity and all control visibility.
The actual uploader's fake-driver test blocks a GPU copy, hides its monitor,
checks that publication is discarded, and resumes Vulkan submission successfully;
it repeats the shutdown check for Quit. No test opens a live OpenVR connection.

## Acceptance

All 401 Python checks passed with 10 optional native tests skipped. The final
full run used the host environment because a local HTTP fixture cannot create
its socket in the restricted sandbox. All 22 Screens checks separately passed
with the native fake runtime enabled, including
the Dashboard/pin regression and updated Vulkan test. All five patch-tool
checks passed, including exact rollback, refused mutations, and reproducing the
upstream hash from this PC's original compositor. Native compilation and
`git diff --check` passed.

The installed Screens executable matches the tested candidate at
`dd6954ee200f809f0589830064231818423fd1722fc496910ec2ed9c902ae4d8`.
The installed compositor matches the patched hash above and its backup matches
the original hash. `screensctl.py` matches the reviewed source. No new OpenVR
client was started and no connected helper was killed or restarted.

The candidate and exact-build compositor transformation are verified locally.
Hardware acceptance remains the repeated Dashboard → monitors transition after
loading the updated helper and compositor on a normal SteamVR start. Check that
monitor capture resumes, game controls return, and locks/resizing still work.
Automated tests do not establish a crash-free headset session.
