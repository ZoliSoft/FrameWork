# Screens M1: one PC monitor in VR

M0 passed in the user's PC desktop session (user-reported `gate: pass`, no query
failures). The complete environment receipt was not copied into the repository.

**M1 is implemented in source and locally compiled; headset and performance
acceptance remain open.** This follows [the design](../MULTI_MONITOR_DESIGN.md) and
[the roadmap](../FrameWork_Master_Roadmap_v0.5.md). This document records the initial
single-monitor milestone. Current development has proceeded, at the user's request,
to the [physical multi-monitor increment](MULTI_MONITOR_M2_PHYSICAL.md); its newer
selection and per-monitor controls supersede the single-monitor instructions below.
Open M1 gates have not been silently accepted.

November 16 live status check: SteamVR autolaunched the registered helper, the
helper reported a 3440×1440 capture with 69 Vulkan submissions and no error, and
its state was `paused` with Dashboard suppression configured. A portal restore
token was saved (its contents were not inspected). This verifies application
launch and capture/submission on the PC; it does not establish visible delivery
to the headset, silent permission restoration on a later session, or performance.

The user subsequently confirmed the floating monitor updates correctly and
Framework/game input works. The missing laser was M1's passive input mode. The
[controller Arrange spike](MULTI_MONITOR_ARRANGE.md) adds movement/resizing,
subsequently confirmed working by the user. Desktop interaction remains open.
The [Panel/Command Bar docking requirement and implemented geometry bridge](MULTI_MONITOR_DOCKING.md)
are now part of the development path.

M1 creates a separate world overlay named **FrameWork Monitor**. Steam's existing
**Desktop** and **Library** tabs are unchanged. The world overlay has no Dashboard
tile to add to Dock/Folders, and the Framework **Screens** module is not built
yet. Close the Dashboard to look for the world overlay, or use `set --pinned yes`
to keep it shown while the Dashboard is open. M1 is display-only: controller
pointer/click/scroll and virtual-monitor creation are later implementations.

## Build and install

Build dependencies are `g++`, `pkg-config`, Qt6 Core/Network development files,
GIO with Unix FD support, PipeWire/SPA development files, Vulkan development files,
and Valve's OpenVR SDK header plus `libopenvr_api.so`. The build script checks these
without installing anything or connecting to SteamVR. It does not need Qt GUI or
WebEngine; the existing PC app still needs its normal PySide6 dependencies.

Point `FRAMEWORK_OPENVR_HEADERS` at an installed SDK's `headers` directory.
`FRAMEWORK_OPENVR_LIB` can override the library directory; otherwise the build
looks in SteamVR's `bin/linux64`, `/usr/lib`, then `/usr/local/lib`.
`FRAMEWORK_PC_STEAMVR` overrides the SteamVR installation root. No SDK or Valve
binary is bundled or downloaded by the installer.

From this checkout, build and install the opt-in M1 helper:

```sh
env FRAMEWORK_OPENVR_HEADERS=/path/to/openvr/headers FRAMEWORK_PC_BUILD_SCREENS=1 bash pc/install-pc.sh
```

The regular installer continues to stage the probe and control tool with Screens
disabled; the native M1 build requires `FRAMEWORK_PC_BUILD_SCREENS=1`. Neither path
registers an application, captures a monitor or launches an OpenVR client.
For a build without installation:

```sh
env FRAMEWORK_OPENVR_HEADERS=/path/to/openvr/headers bash pc/build-screens.sh /tmp/framework_screens
```

The November 16 development build was compiled against Valve's official OpenVR
header fetched into `/tmp/framework-openvr-sdk`, the local SteamVR library and
the PC's installed development packages. That temporary header path can be used
for this session; it is not a persistent SDK installation.

## Enable on the next SteamVR session

Close SteamVR normally before enabling. Then run the installed control tool:

The commands below work in fish and Bash and use the default installation
directory. If `XDG_DATA_HOME` was customized, substitute its `framework-pc`
directory for `~/.local/share/framework-pc`.

```sh
python3 ~/.local/share/framework-pc/screensctl.py enable
```

This command validates the native executable, creates a manifest, registers its
path and enables autolaunch using the PC's user-level SteamVR configuration files.
It never opens OpenVR. It refuses registration while SteamVR or a Screens helper
is running. Configuration and installation must resolve inside the user's home.

Registration uses SteamVR's internal `appconfig.json` / per-app `.vrappconfig`
file interface, observed on this PC, because live API registration would require
a temporary OpenVR client. Existing manifest entries and unrelated fields are
preserved, and original configuration files get a `.framework-before-screens`
backup before the first change. **Actual autolaunch through this route is still
part of the M1 hardware gate.** `--steam-config` can select a non-default SteamVR
configuration directory; otherwise the control tool reads OpenVR's saved config
path and falls back to the normal Steam directory.

Start SteamVR normally and begin PC streaming to the Frame. SteamVR launches
`framework_screens --steamvr` once. The helper reads its settings before connecting;
if disabled, it exits without opening OpenVR. Manual invocation without the
manifest argument is refused when enabled. Do not launch a second copy for testing.

The PC's screen-sharing portal asks for **one physical monitor**. Choose it in the
PC desktop dialog. The helper requests persistent permission, atomically saves
each rotated restore token in `~/.config/framework-pc/screens_token` with mode 0600,
and uses that token on the next session. The token is never returned in status.
Cancelling or revoking permission drops capture and reports an error while keeping
the existing OpenVR connection until SteamVR quits.

## Status, placement and visibility

These commands use saved configuration or a private local socket:

```sh
python3 ~/.local/share/framework-pc/screensctl.py status --summary
python3 ~/.local/share/framework-pc/screensctl.py hide
python3 ~/.local/share/framework-pc/screensctl.py show
python3 ~/.local/share/framework-pc/screensctl.py set --width 2 --y 1.4 --z -1.5 --yaw 0
python3 ~/.local/share/framework-pc/screensctl.py set --pinned yes
```

`status` without `--summary` prints JSON: connection and capture state, last error,
dimensions, FPS cap, texture path, and received/submitted/dropped frame counts.
The companion also exposes this receipt on its authenticated `GET /screens`
endpoint, on demand. Routine `/status` polling does not query the helper. The
socket is under `$XDG_RUNTIME_DIR/framework-pc/screens.sock`, in an owner-only
directory, and accepts only status requests.

Placement uses SteamVR's standing world coordinates, with metres for width and
X/Y/Z, and degrees for yaw. The default screen is 2 m wide, centred at
`(0, 1.4, -1.5)` in the standing universe, with opacity 1. It stays fixed in the
world rather than following the headset. Use `set --x`, `--y`, `--z`, `--yaw`,
`--width` or `--opacity` to adjust it. It hides and pauses capture while the Dashboard
is open by default; `set --pinned yes` keeps it shown there. Settings are validated
and written atomically in `~/.config/framework-pc/screens.json`, schema version 1.

Capture defaults to a 30 FPS cap, also bounded by the headset's reported refresh
rate. `set --fps 15` lowers CPU/upload cost. Raising the negotiated capture cap
requires the next SteamVR session; runtime changes can lower it immediately.
Only a newly delivered frame is uploaded. Hidden streams are made inactive and
the renderer waits. Capture and upload work run separately from the OpenVR event
thread. M1 uses a mapped SHM copy, then persistent Vulkan overlay textures based
on FrameWork's native panel uploader. `raw-shm` is the fallback if Vulkan submission
is unavailable; this fallback may visibly flicker and needs observation.

M1's passive mode does not request controller input or interactive-overlay flags.
The [Arrange spike](MULTI_MONITOR_ARRANGE.md) unlocks movement/resizing. Use the physical
PC mouse and keyboard with the chosen desktop. Controller input, SteamVR keyboard,
multiple screens, virtual monitors, layouts and the Screens UI remain later
milestones. Accepted frame formats are BGRx/BGRA/RGBx/RGBA with valid mapped SHM
bounds and positive row strides (or a tightly packed implicit stride). Frame size
is bounded to 8192×4320 and 16 million pixels. A resolution change or capture/GPU
failure drops the screen and requires the next SteamVR session to capture again;
M1 never retries by disconnecting/reconnecting OpenVR.

## Disable and recovery

```sh
python3 ~/.local/share/framework-pc/screensctl.py disable
```

The running helper reads this within one second, hides the overlay and deactivates
the PipeWire stream. The OpenVR connection stays open. Once disabled, subsequent
SteamVR launches make the helper exit before initialization. The saved manifest
registration is harmless while disabled. `enable` can re-enable an already-connected
helper during the same session without rewriting registration or launching anything.
If the helper is absent, enabling requires offline setup for the next SteamVR
session. Capture/graphics failures still require that next session.
To remove it entirely, first disable,
quit SteamVR normally, remove only this manifest path from `manifest_paths`, and
remove `vrappconfig/com.framework.screens.vrappconfig`. Do not replace the whole
appconfig with a backup if other apps have been registered since that backup.

SIGTERM, SIGINT and SIGHUP pause the helper; they do not disconnect it. Use Screens
visibility/configuration for normal operation. Quit SteamVR normally to end the
connection. On its Quit event the helper acknowledges, closes the portal session,
joins workers, clears textures/overlays and shuts down OpenVR once. There is no
helper supervisor, restart loop, IPC quit command or companion launch path.

## M1 acceptance receipt

With the same game/scene, resolution and stream settings, record Screens disabled
on a fresh SteamVR launch, one screen shown, then the screen hidden. Inspect:

- The chosen desktop is readable in the Frame while PC streaming, remains in the
  world in Home and a game, and uses the correct colors/orientation.
- `status --summary` reports the expected dimensions, no error, and increasing
  submissions while the desktop changes. Submissions stop after hiding; the same
  connected helper resumes after showing. Physical mouse/keyboard still work and
  the game keeps its controller input.
- Record helper/companion CPU and RSS (for example with `pidstat` if installed),
  GPU utilization with `nvidia-smi dmon`, SteamVR's built-in performance graph,
  and stream bitrate/loss in FrameWork Diagnostics. Read frame timings from the
  existing SteamVR UI; **do not run a separate PC OpenVR timing/probe client**.
- Quit/restart SteamVR normally, confirm clean helper exit and one new helper on
  restart, restored permission behavior and an intact VR Link stream. Review
  SteamVR logs for unexpected swap-texture teardown during show/hide or errors.
- Observe a longer game session for stalls, flicker or capture errors. A crash
  can still disconnect the client; simulated tests do not establish a safe soak.

User acceptance of this receipt precedes M2. Four-screen measurements belong to
M2; M1 cannot produce them.

## Local verification

```sh
python3 -m unittest discover -s tests -p 'test_screens.py' -v
python3 -m unittest discover -s tests -p 'test_pc_install.py' -v
python3 -m unittest discover -s tests -p 'test_pc_companion.py' -v
bash -n pc/build-screens.sh pc/install-pc.sh
```

Native lifetime tests additionally use `FRAMEWORK_TEST_SCREENS_BINARY` and
`FRAMEWORK_OPENVR_HEADERS`. They intercept all OpenVR calls with a fake runtime
and use an isolated test D-Bus session. They verify disabled/manual launches,
one initialization, errors/disable/SIGTERM retaining the connection, monitor-only
portal options, cancelled selection, and one acknowledged Quit/shutdown. They
do not connect to real SteamVR, the desktop portal or PipeWire capture. Native
frame tests cover SHM allocation/chunk bounds, row padding, offsets and channels.
Real capture negotiation, GPU submission, SteamVR autolaunch and headset image
delivery are still unverified.

API references: [portal ScreenCast](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html),
[PipeWire video input example](https://github.com/PipeWire/pipewire/blob/master/src/examples/video-play.c),
[Valve OpenVR headers](https://github.com/ValveSoftware/openvr/blob/master/headers/openvr.h).
