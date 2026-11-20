# Screens M0: environment preflight

Implemented in source on November 16, 2026. **User reported `gate: pass` with no query
failures; proceeding to M1.** The full receipt was not copied into the repository.
This is the first milestone of [the multi-monitor design](../MULTI_MONITOR_DESIGN.md),
under Phase 5 / D-030 of [the roadmap](../FrameWork_Master_Roadmap_v0.5.md).
The [M1 helper is now implemented in source](MULTI_MONITOR_M1.md), pending hardware
acceptance. Virtual outputs and the Screens UI are still planned.

## Run in the PC desktop session

From this checkout, as the logged-in desktop user:

```sh
python3 pc/screens_probe.py
python3 pc/screens_probe.py --json > /tmp/framework-screens-m0.json
```

The second command prints the full versioned receipt, including every unique
DMA-BUF format/modifier pair. Output redirection creates the receipt; the probe
itself writes no files. Run locally in the KDE desktop terminal so it inherits
the real session D-Bus and Wayland environment. Do not use sudo or invent session
environment variables to make a check pass.

The PC installer stages this tool alongside the companion. After installing the
updated source, it can also be run with:

```sh
python3 "${XDG_DATA_HOME:-$HOME/.local/share}/framework-pc/screens_probe.py" --json
```

No installation is needed to run it from source. The installer does not run the
check, register a SteamVR app, or enable a Screens service. Companion startup and
routine status polling do not import or invoke it.

## Evidence and result

The tool queries only:

- Session type and desktop from the process environment; KWin/portal D-Bus name
  ownership from the session bus.
- Installed package versions with `pacman -Q`: KWin, Plasma, the portal frontend
  and KDE backend, PipeWire, NVIDIA userspace and Wayland tools. These are installed
  versions, not proof of the versions loaded into running processes.
- The already-running portal's ScreenCast `version`, `AvailableSourceTypes` and
  `AvailableCursorModes` through `Properties.Get`. Source bits are monitor = 1,
  window = 2 and virtual = 4. Unknown bits are preserved in the receipt.
- The live PipeWire core version with `pw-cli info 0`.
- GPU names and running driver versions with a filtered `nvidia-smi` query.
- The compositor's DMA-BUF protocol and format/modifier pairs with
  `wayland-info -i zwp_linux_dmabuf_v1` (wayland-utils).

Each subprocess has a four-second timeout. An absent portal is reported without
trying to activate it. The check never creates a portal session, requests screen
or input permission, opens OpenVR, captures pixels, creates an output, installs a
dependency, changes a setting or starts/restarts a service. The receipt excludes
raw tool output, stderr, hostnames, device paths and permission/restore tokens.

Exit status and `gate` have the same meaning:

| Exit | Gate | Meaning |
|---|---|---|
| 0 | `pass` | The planned desktop environment, required versions, live services, monitor/virtual source flags and compositor modifier list were observed. User acceptance is still pending. |
| 1 | `blocked` | A known prerequisite is absent or unsupported, such as X11, no KWin, or no virtual source flag. Other evidence may also be missing. |
| 2 | `incomplete` | A prerequisite could not be verified, such as a missing tool, session bus access failure, timeout or unrecognized output. |

Each check records `pass`, `blocked` or `unknown`. Missing data is never treated
as supported. A nonzero result still prints the receipt. On other distributions,
the Arch package query currently reports unknown versions; this probe targets the
CachyOS configuration in the design and does not install anything to repair it.

The KDE backend's name ownership is supporting evidence; it does not establish
which backend the frontend selected. The compositor's modifier list describes
Wayland buffer support. It does **not** prove that a PipeWire capture will negotiate
those modifiers or that NVIDIA Vulkan can import them. Those remain capture/GPU
measurements in M1/M2. Advertised virtual source support likewise does not prove
mode changes or crash cleanup; those remain M3 tests.

## Build and activation pathway

Review the M0 receipt and resolve any blocked/unknown prerequisite before accepting
M0. The design requires user acceptance at each milestone. A passing receipt does
not automatically advance a milestone or enable capture.

The next milestone is [M1](MULTI_MONITOR_M1.md): `pc/native/framework_screens`, built by
`pc/install-pc.sh`, capturing **one physical monitor** through the portal and
PipeWire's SHM path and drawing a world overlay on the PC compositor. SteamVR owns
launch via an application manifest. The helper must read its disabled-by-default
configuration before OpenVR initialization, connect only once, remain connected
when screens are hidden, and shut down only on SteamVR's quit event. The companion
must use local IPC for status and control; it must never start an OpenVR probe or
manually launch the helper into a running SteamVR session.

M1 acceptance must establish that the overlay reaches the Frame through the
existing PC stream, quit/restart preserves VR Link, and idle cost is measured.
M2 then adds multiple monitors, DMA-BUF, pause-on-hide, layouts, Arrange and the
Frame/PC Screens controls. M3 adds up to three virtual monitors and their cleanup;
M4 adds controller/keyboard input; M5 adds polish and backups. No additional video
stream, privileged display configuration or Windows implementation is part of this
path. M0's probe does not install or activate a native helper; M1 supplies the opt-in build.

## Validation

```sh
python3 -m unittest discover -s tests -p 'test_screens_probe.py' -v
python3 -m unittest discover -s tests -p 'test_pc_install.py' -v
bash -n pc/install-pc.sh
```

The probe tests use simulated desktop replies, including unsupported source masks,
missing services/tools, malformed replies, timeouts, modern/legacy modifier output
and incomplete package queries. The installer test stages the exact probe and
checks its CLI without opening a desktop connection. These tests do not establish
hardware acceptance. The user has since reported the live M0 result as passing.

API reference: [ScreenCast properties and persistence](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html).
