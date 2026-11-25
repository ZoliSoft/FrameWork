# Multi-monitor while PC streaming: design

Status: **M0, monitor visibility and controller Arrange user-confirmed. Revision 9 implements a standalone Monitors module in the Panel/Bracer, dynamic virtual displays (eight active displays total), curvature, controller desktop input/joystick scrolling and calibrated Panel/Command Bar docking. Native, portal, bridge and UI tests pass. New input/docking and performance need headset acceptance.** See the [interaction update](history/MULTI_MONITOR_INTERACTION.md).
See [M0 evidence and build pathway](history/MULTI_MONITOR_M0.md) and [M1 build, activation and acceptance](history/MULTI_MONITOR_M1.md).
Roadmap Phase 5, item 4 (D-028, D-030). Written November 16, 2026
against FrameWork v1.0.22 development. M0 passed on the user's PC; capture, GPU and
VR Link behavior have not been measured. Items marked *verify* remain milestone checks.

## Goal

While the Frame streams from the PC, show several of the PC's monitors in the headset at once,
each placed and sized where the wearer wants it, and add **virtual monitors** that exist only
for the headset. Today Steam's Desktop tab shows one monitor at a time, inside the Dashboard.

Wanted:

- Physical and virtual monitors, up to eight active outputs total, as separate screens in VR.
- Screens that stay in the world (in SteamVR Home and in games), not only while the Dashboard is open.
- Layouts: arrange screens by hand and save them as named layouts (for example "Desk", "Wall of
  three", "Sofa").
- Point and click on a screen with the controller; type with a real keyboard or SteamVR's.
- No cost when no screen is shown, and no harm to the game stream or controller input.

Not goals: replacing Steam's Desktop tab, or streaming screens to the Frame outside PC streaming.
Windows was not a goal of this design; it is now part of the public launch (roadmap D-036).

## Constraints from this setup

1. **One OpenVR connection, held for the session.** On this PC, any OpenVR client disconnecting
   makes the VR Link driver tear down its swap textures, which can crash the running game. The
   screens process connects once and leaves only on `VREvent_Quit`. Nothing else in FrameWork
   opens OpenVR on the PC: no probes, no health checks, no reconnect loops.
2. **The stream's bandwidth is the game's.** FrameWork already holds file transfers to 20 MB/s
   while streaming. A second video stream to the Frame would compete with the game stream over the
   same Wi-Fi.
3. **Only revertible user-level changes.** No EDID overrides, driver settings, kernel parameters or
   files outside the user's home. Virtual monitors must disappear when the session ends, even
   after a crash.
4. **The PC:** CachyOS, NVIDIA RTX 4090. The desktop is assumed to be KDE Plasma 6 on Wayland
   (*verify*: session type, KWin, xdg-desktop-portal-kde, PipeWire and NVIDIA driver versions).
5. **FrameWork's style:** themed, with the Frame panel as the reference. Settings live where the
   thing they control lives (here, the PC).

## Where the screens are drawn

### Option A: on the PC, as SteamVR overlays (recommended)

While streaming, SteamVR runs on the PC and the Frame shows the PC compositor's output. An
overlay application on the PC submits each monitor as an OpenVR overlay texture; the PC
compositor draws it into the frames that are already being encoded and sent.

- No extra network traffic: screens arrive inside the existing stream.
- Capture and display stay on one GPU. With DMA-BUF import, a monitor reaches its overlay
  without a CPU copy.
- The same route as Desktop+, OVR Toolkit and WlxOverlay-S (on Linux). WlxOverlay-S is GPL-3.0:
  a reference for which Wayland routes work, not a source of code.
- Risk: it is an OpenVR client on the PC, so constraint 1 governs its whole life (see Lifecycle).

### Option B: on the Frame, as FrameWork surfaces

The PC encodes each screen and sends it to the Frame. FrameWork's native panel helper decodes it
and shows it as its own overlay. This costs a second encoder and a second stream over the
game's Wi-Fi, adds latency, and screens would be drawn outside the PC compositor's frame pacing.
**Rejected** as the main route. It is reconsidered only if Option A cannot work (M1 shows
overlays from PC applications don't reach the Frame).

### Option C: Steam's own Desktop tab

Steam shows one monitor per Desktop tab and only inside the Dashboard. There is no supported
way to show several at once or to keep them in the world. This is not a FrameWork option, but it
stays useful alongside (FrameWork's Panel already steps aside over it).

## Architecture (Option A)

```
 KWin (Wayland)
   │  xdg-desktop-portal ScreenCast (+ RemoteDesktop for input)
   │  one portal session: chosen monitors + virtual monitors
   ▼
 PipeWire streams (DMA-BUF, SHM as fallback)
   ▼
 framework_screens (PC, C++)  ── one OpenVR overlay connection per SteamVR session
   │  one overlay per screen; texture updated only when PipeWire delivers a new frame
   │  local socket (JSON lines, same style as the Frame helpers)
   ▼
 framework_pc (PC companion) ── RPC to the Frame panel and the PC app
```

### framework_screens

A new C++ program in `pc/native/`, built by `pc/install-pc.sh` like the Frame's helpers.

- **Capture:** the xdg-desktop-portal ScreenCast interface. One session selects all wanted monitors
  (`SourceType` monitor) and creates virtual monitors (`SourceType` virtual). The portal asks once.
  With `persist_mode = 2`, its restore token is kept in `~/.config/framework-pc/screens_token`, so
  later sessions open without asking until the user revokes it.
- **Frames:** PipeWire streams negotiated as DMA-BUF with the modifiers NVIDIA's Vulkan driver
  can import, then copied into the overlay's texture and submitted with `SetOverlayTexture`
  (Vulkan). If the import is refused, the stream is renegotiated as SHM (memfd) and uploaded. The
  Frame panel's texture path already includes this fallback (`uploader.upload`, then `rawUpload`).
  *Verify:* that DMA-BUF import works on this driver.
- **Pacing:** a screen is uploaded only when a new frame arrives (KWin sends damage-driven frames),
  capped at the headset's refresh rate. A hidden screen pauses its stream (`pw_stream_set_active`
  false), so it costs nothing.
- **Overlays:** one `VROverlay` per screen, key `com.framework.screen.<n>`, absolute placement
  in the standing universe (or relative to the Dashboard, per screen), optional curvature, alpha
  and width in metres. They take SteamVR's laser only while aimed at, like the Frame panel's
  laser gate, so a game keeps its controllers otherwise.
- **Input:** overlay mouse events become absolute pointer motion and button events through the
  portal's RemoteDesktop interface for that stream, which keeps KWin's own input permission. Scroll
  comes from `VREvent_ScrollSmooth`. Keyboard input is the physical keyboard (already on the PC)
  or SteamVR's keyboard sent as key events. No uinput, so no udev rule or group change.

### Virtual monitors

The ScreenCast portal's virtual source asks KWin for an output that exists only while the portal
session is open, so it disappears on exit or crash (constraint 3). KDE arranges it beside the
others and lets windows be moved onto it as usual.

- Its resolution is set after creation with KDE's output configuration (`kscreen-doctor` or the
  KScreen D-Bus API) from presets: 1920×1080, 2560×1440 and 3840×2160 at 60 Hz. *Verify:* that KDE
  keeps a mode change on a virtual output, and what refresh rate it runs at.
- KDE may move windows when an output appears or goes. FrameWork records which windows were on
  each virtual monitor and, when it closes, asks before moving them back (*verify* what KWin does).
- Alternatives, not chosen: KWin's `zkde_screencast_unstable_v1` virtual output (what
  krfb-virtualmonitor uses) avoids the portal dialog but needs a privileged-interface desktop
  entry; a dummy HDMI/DP plug is real hardware and works everywhere but cannot be removed by
  software; an EDID override breaks constraint 3.

### Lifecycle

- SteamVR starts the program. FrameWork registers a SteamVR application manifest
  (`framework_screens.vrmanifest`, overlay type, `is_dashboard_overlay`, auto-launch). The
  companion never starts it by hand while SteamVR runs.
- It calls `VR_Init(VRApplication_Overlay)` once. Overlays are created and removed during the
  session; the connection stays open. On `VREvent_Quit` it acknowledges, closes the portal session
  (removing virtual monitors), calls `VR_Shutdown` and exits.
- Turning Screens off in settings hides and pauses every screen. It never disconnects; the process
  stays until SteamVR quits. Turning Screens off before SteamVR starts means the process exits at
  once without calling `VR_Init` (it reads its config first).
- A crash still disconnects. To keep that rare, capture and Vulkan work run behind the OpenVR
  thread's back: a failed screen is dropped and reported, and the process carries on.
- The companion and the PC app learn its state over the local socket only, never through OpenVR.

### Settings and UI

Settings are stored on the PC in `~/.config/framework-pc/screens.json` (atomic writes, validated;
backup inclusion is planned): which monitors, the virtual monitors and their sizes, layouts, and
per-screen size, distance, curvature and opacity.

**November 16 requirement:** Framework monitors are docking targets for the Panel
and Command Bar during M2. The geometry/identity bridge is implemented in source;
actual attachment remains open. The existing Frame surfaces and PC monitors live
in different runtimes, so a verified runtime mapping or PC-side rendering route
is required. See [docking contract and acceptance](history/MULTI_MONITOR_DOCKING.md).

- **Frame panel:** a **Screens** module (rail icon, also offered on the Bracer's arm). It lists
  screens with show/hide switches, layouts to switch between, **Add Virtual Monitor**, and
  **Arrange**, which makes each screen grabbable (move with the grip and resize from the corner,
  as the Frame panel works). It talks to the companion over the existing paired TLS connection.
- **PC app:** Frame Controls gains **Screens** beside Panel and Bracer, with the same settings and
  a map of the layout seen from above, to scale (as the Bracer preview).
- Layout presets to start from: one curved screen ahead; three across in an arc; two stacked; a
  wall (all monitors as on the desk, enlarged).
- The Panel and Command Bar already step aside over Steam's Desktop tab. Screens do the same over
  the Dashboard when it opens, unless pinned.

## Cost and measurements

On an RTX 4090 the copy and submit cost of a few 4K screens is small next to a game. Two costs
are watched:

- **Encode:** screens add detail to the streamed frame. Visible text raises the stream's bitrate
  needs; this is measured with Connection Health and Incident Capture.
- **Frame pacing:** overlay submits must not delay the game's frames. Uploads happen on their own
  thread and only on new frames.

Recorded at each milestone, with screens off, one screen and four screens: PC GPU time
(`nvidia-smi dmon`), compositor frame timing (SteamVR's performance graph), stream bitrate and
packet loss (Diagnostics), and the companion's and framework_screens' CPU and memory.

## Milestones

| | Deliverable | Gate |
|---|---|---|
| M0 | **User-reported pass:** read-only `pc/screens_probe.py`, run by the user. `gate: pass`, no query failures; full environment receipt not copied. [Usage and receipt](history/MULTI_MONITOR_M0.md). | Portal ScreenCast offers monitor and virtual sources; DMA-BUF modifiers listed. |
| M1 | **User confirmed floating-monitor visibility and normal Framework/game input in passive mode.** SHM capture, Vulkan/raw world overlay, offline manifest registration and session lifecycle. Lifecycle/performance acceptance remains open. [Build and acceptance](history/MULTI_MONITOR_M1.md). | The screen reaches the Frame while streaming (observed); SteamVR quit/restart leaves the stream intact; no gameplay input loss; idle cost measured. |
| M2 | Several monitors, DMA-BUF, Screens UI, layouts and docking. **Physical multi-monitor SHM capture and PC controls implemented:** independent locks, persisted placement, visibility and scaling. [Physical increment](history/MULTI_MONITOR_M2_PHYSICAL.md). Single-monitor Arrange user-confirmed. DMA-BUF, layouts, headset UI and actual [docking](history/MULTI_MONITOR_DOCKING.md) remain open. The [November 17 interaction update](history/MULTI_MONITOR_INTERACTION.md) adds handles, Panel/Bracer controls, curvature and multiple virtual outputs, with headset acceptance open. | Four screens: no frame-time regression and a bounded bitrate increase, measured; attached surfaces follow monitor movement/resize correctly across stream, runtime and recenter transitions. |
| M3 | Virtual monitors: add/remove, size presets, cleanup on exit and after `kill -9`. Revision 5 adds up to three virtual displays through separate portal sessions on one VR connection. Removal, resolution presets and cleanup/soak acceptance remain open. | KDE's layout is back to normal after every exit path. |
| M4 | Input: laser pointer, click, scroll, SteamVR keyboard. | Games keep controller input except while a screen is aimed at. |
| M5 | Polish: per-game layouts, Dashboard behaviour, Bracer shortcut, backups, release notes. | Hardware acceptance by the user. |

Each milestone ends with the user's acceptance in the headset, and nothing goes further without it.

## Risks

| Risk | Effect | Handling |
|---|---|---|
| A crash of framework_screens disconnects from OpenVR | VR Link tears down its swap textures; the game may crash | Capture and texture work isolated from the OpenVR thread; long soak tests in M1/M2; screens off by default |
| PC overlays do not reach the Frame over VR Link | Option A fails | Checked first in M1; fall back to Option B only after a separate decision |
| NVIDIA DMA-BUF import refused | Higher CPU and copy cost | SHM fallback, measured; a 4K60 SHM copy is affordable on this PC |
| Portal asks every session | Annoying | Restore token (`persist_mode = 2`) |
| KDE moves windows when a virtual monitor appears or goes | Windows end up elsewhere | Recorded and offered back on close; documented |
| Text on screens raises the stream's bitrate | More artefacts in the game stream | Measured; per-screen frame cap and a "pause while gaming" option |

## Open questions for the user

1. Is the PC on KDE Plasma (Wayland)? Another desktop changes the capture and virtual-monitor route.
2. How many virtual monitors, and at what resolution?
3. Should screens show in games, only in SteamVR Home, or only when called up?
4. Is mouse and keyboard on the PC enough at first, or is laser input needed from M1?
