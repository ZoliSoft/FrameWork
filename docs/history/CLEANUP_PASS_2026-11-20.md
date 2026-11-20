# Cleanup and clarity pass (2026-11-20)

A review of the Frame app and the PC app on top of the uncommitted Panel/Bracer/PC revision
(`PANEL_BRACER_AND_PC_REVISION_2026-11-20.md`). Goals: ease of use, clear features, efficient code.
The UI was reviewed from real renders of the PC window (offscreen Qt, live Frame data) and the
service's cost was measured on the Frame.

## Efficiency

**Frame service idle cost: 6.5% → 2.2% of one core** (30 s samples of `frameworkd.py`, panel
closed, PC paired, PC monitor helper not running; reads 222 → 62 KB/s, read syscalls 490 → 93/s).

- `watch_monitors` treats a paired PC as active and polled `/screens/docking` every 100 ms. Each
  poll is a new TCP + TLS connection to the PC (measured 3.6 ms of Frame CPU; the PC pays the
  accept too). When the PC answers with no monitor geometry (its monitor helper is not running) or
  does not answer at all, it now asks once a second, and the 60 Hz grip relay sleeps. Rates while
  monitors are available are unchanged. Tests: `test_monitor_alignment` (fail on the old code:
  12 requests in 1.2 s; now at most 2).
- `steamvr_running()` (Controls every 3 s, the panel keep-warm every 8 s) read `/proc/*/comm` for
  every process until it reached `vrcompositor`, about 500 reads and 8 ms each time. It remembers
  the compositor's PID now. Test: `test_overlay.SteamVRRunningTests`.

## Clarity (shared Settings UI, headset and PC)

- **Unavailable SteamVR settings say why.** `vrToggle`/`vrChoice`/`vrStepper` took a `reason`
  and never showed it, so rows greyed out silently (for example Tweaks → Disable floor
  reflections). Each unavailable row now has a line such as "Start streaming from the PC to change
  this." or "SteamVR is not running. Showing its last values."
- **Settings → General and System are single pages.** General was three sub-tabs (Interface held
  one switch); System was three (About held one line). Panel and Bracers keep their sub-tabs.
- **No duplicate settings in the PC app.** Settings → FrameWork on the PC shows General and System
  only: Panel and Bracer settings are under Frame Controls beside their VR preview, and folders,
  backups and the PC capture service are under Settings → PC Companion. A line at the top says so.
  The headset (and the PC's VR preview) keep all four tabs.
- About shows the running version instead of a hard-coded "1.0.22".
- Long module names in two-column switch grids no longer run into their switch.

## PC app

- Dashboard: no clipped readings (shorter captions; disks and memory read "870 GiB free",
  "6.5 GiB used" with the totals in tooltips); "1 app"; Clipboard buttons "To Frame" / "From Frame";
  Desktop Capture's restart moved from the card header (beside its remove ×) to the card's foot
  as "Restart Steam and SteamVR" (still confirmed).
- PC Companion → Monitors pointed to "Settings → FrameWork → General" for Frame Integration; it is
  in System. The capture switch no longer repeats its row's name.

## Code cleanup

- Removed dead code: `vr_link_state` and its test, `Window._enable_card_reorder`,
  `Window.open_frame_module` with the state only they used (`boards`, `_pending_frame_page`),
  and `stripCollapsed` in `main_ui.js`.
- One version source: the service, `frameworkctl` and backups use `framework.__version__`. A new
  test (`test_deployment.VersionTests`) checks release.json, `__init__`, every manifest,
  install.sh and the PC's two constants agree.

## Validation

- Python: 43 modules, 498 cases (22 optional skips). JavaScript: all 7 files.
- Installed on the Frame (`releases/v1.0.22-20261120193244-184539`, runtime hashes match the
  source, `doctor` clean) and the PC (`install-pc.sh`; installed files match).

## Test checklist

1. Headset → Settings → General: Interface, Streaming and Eye Tracking on one page. With no PC
   stream, streaming rows show "Start streaming from the PC to change this."; while streaming they
   change normally.
2. Headset → Settings → System: Modules, Monitors (both switches), Storage, Backup, About (version).
3. PC → Settings → FrameWork: General and System tabs only, with the pointer line; Frame
   Integration works from System; the PC capture switch works from PC Companion → Monitors.
4. PC → Tweaks: Disable floor reflections explains why it is unavailable when SteamVR is off.
5. PC → Dashboard: no truncated readings or buttons; Desktop Capture's restart still asks first.
6. Monitors: start SteamVR on the PC with monitors enabled; docking appears within about a second
   of the monitor helper starting and behaves as before.

## Not changed (candidates for later)

- The remaining idle cost is mostly other per-request TLS connections to the PC (stream transport
  every 3 s, PC status every 5 s). Keep-alive on both sides (the PC server speaks HTTP/1.0) would
  remove most of it.
- Bracer settings keep their third tab level (Fit → Body Fit / Handle / Saved Position; Buttons →
  Placement / Modules / Quick Actions); they are new and under test.
- Structural splits of `server.py`'s 1,160-line `rpc`, the 2,700-line PC `Window` class and the
  5,700-line `main_ui.js` are worth doing between test cycles, not just before one.
- Repository clutter: about 30 old release zips in the root (git-ignored) and about 45 dated
  revision documents in `docs/`.
