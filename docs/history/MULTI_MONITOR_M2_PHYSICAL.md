# Screens: multiple physical monitors

The [November 17 interaction update](MULTI_MONITOR_INTERACTION.md) adds standard
handles, correct grab ownership, in-VR locking, Panel/Bracer Screens controls,
curvature and multiple virtual outputs. This document records the earlier increment.

November 16 development increment. The user confirmed controller Arrange works
and requested multiple monitors first, followed by curvature. This increment
implements physical multi-monitor capture, placement locks, saved geometry,
visibility and scaling. Revision 4 also captures portal-selected virtual monitors.
It does not accept the full M1/M2 performance or lifecycle gates. Managed virtual
monitor controls/presets, curvature, desktop input and real Panel/Command Bar
attachment remain open.

## Load the update

Stage the helper and PC controls from this checkout:

```sh
env FRAMEWORK_OPENVR_HEADERS=/tmp/framework-openvr-sdk bash pc/install-screens.sh
```

Use an installed SDK header directory if the temporary development headers no
longer exist. The installer replaces files atomically and leaves running services,
the active helper, manifest, config and SteamVR connection alone. Quit SteamVR
normally and start it again. Restart the PC GUI to load **Frame Controls → Screens**:

```sh
systemctl --user restart framework-pc-gui.service
```

Do not kill or manually relaunch the connected helper. First-time registration is
still the opt-in [M1 setup](MULTI_MONITOR_M1.md).

The first start of this update deliberately requests a fresh monitor selection:
choose the displays you want in the PC sharing dialog. The helper requests the
physical and virtual display types advertised by the desktop portal, excluding
application windows. One portal session accepts one to eight sources and gives each a separate capture stream,
texture worker and world overlay. Persistent permission is requested and its
rotating restore token is saved privately for later sessions. Whether the dialog
can be skipped is controlled by the desktop portal's permission policy.

**Choose Monitors…** schedules another selection for the next normal SteamVR
start. It does not replace capture during an active game. A failed/cancelled
selection retains the OpenVR connection and reports an error until SteamVR quits.

## Controls and persistence

The PC Screens view offers per-monitor **Show**, **Placement Locked**, width in
metres, **Smaller**, and **Larger**, plus Show All, Hide All, Lock All and Unlock All.
Unlocking just one monitor leaves the others locked. A placement lock prevents
controller movement/resizing; explicit size/placement controls still work while
locked. Smaller/Larger multiply width by 0.8/1.25. Height follows the source aspect
ratio, so scaling changes the VR size rather than the desktop's resolution.

Equivalent commands (fish and Bash, default installation):

```sh
python3 ~/.local/share/framework-pc/screensctl.py list
python3 ~/.local/share/framework-pc/screensctl.py lock off --screen monitor-1
python3 ~/.local/share/framework-pc/screensctl.py lock on --screen monitor-1
python3 ~/.local/share/framework-pc/screensctl.py scale 0.8 --screen monitor-1
python3 ~/.local/share/framework-pc/screensctl.py set --screen monitor-1 --width 2.5
python3 ~/.local/share/framework-pc/screensctl.py hide --screen monitor-1
python3 ~/.local/share/framework-pc/screensctl.py show --screen monitor-1
python3 ~/.local/share/framework-pc/screensctl.py hide
python3 ~/.local/share/framework-pc/screensctl.py show
python3 ~/.local/share/framework-pc/screensctl.py lock on
python3 ~/.local/share/framework-pc/screensctl.py select
python3 ~/.local/share/framework-pc/screensctl.py status --summary
```

`hide` without an ID hides all displays while retaining individual visibility
choices. `show` without an ID shows all saved displays. Dashboard suppression still
applies unless pinned (`set --pinned yes`, optionally with `--screen`). Lock All
turns off Arrange; Unlock All enables it. Aim/trigger carry and scroll resizing
use the [accepted Arrange interaction](MULTI_MONITOR_ARRANGE.md).

Each source is matched to a saved logical `monitor-N` using a unique portal ID,
or the portal's output/mapping name when IDs are absent, empty or duplicated.
IDs are optional in the [ScreenCast specification](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html).
If neither identifier is supplied, a unique desktop position is used, then a
unique desktop size (including KDE's whole-desktop stream). Geometry-based
identities preserve placement while that desktop geometry stays the same; they
cannot identify a physical monitor across arbitrary desktop layout changes.
Per-screen status reports `identity_method`. PipeWire nodes and stream order are
never used as saved identities.
The first monitor inherits existing single-monitor placement. Newly selected
monitors get initial positions beside it; previously known monitors keep their
placement. Sources that remain indistinguishable after these fallbacks report an
actionable error asking for individual physical displays. A new identity receives
a new saved slot.

Config schema 1 now optionally contains `screens` (up to 32 remembered source
placements) and `selection_revision`. Per-monitor position, yaw, width, opacity,
visibility and placement lock are written atomically to
`~/.config/framework-pc/screens.json`. Controller geometry is saved after release;
game-launch events do not recenter, clear or rewrite it. Normal SteamVR restarts
reload these settings. A standing-space recenter changes the coordinate frame and
is advertised through `space_revision`, rather than treated as a game launch.

All ready monitors publish independent IDs, poses, aspect-correct sizes and
visibility in the [docking contract](MULTI_MONITOR_DOCKING.md). Moving or scaling a
screen updates that geometry. Actual Frame-side attachment still needs a verified
mapping between the two runtimes or PC-side rendering of the attached controls.

## Verification and remaining gates

The native build passes isolated tests using a fake OpenVR runtime, a private
D-Bus portal and fake PipeWire streams; they never contact a live desktop/VR
server. The multi-stream test verifies normal, missing, empty and duplicated IDs,
output names, geometry, KDE whole-desktop metadata and mixed physical/virtual
sources, distinct images and sizes, independent
pause/resume, isolated unlocking, aspect-preserving scaling, unchanged geometry
on a simulated game launch, identity/layout restoration when source order reverses,
restore-token reuse, deferred reselection, and one connection/shutdown per session.
Existing configuration, controller, frame bounds, docking, companion, GUI and
installer tests also cover this path.

On the real headset, confirm all chosen screens appear, arrange/scale them, lock
them, launch a game, hide/show one and all, then normally quit/restart SteamVR and
check placement and permission restoration. Check controller input aimed away and
while locked, Framework Panel/Bracer behavior, colors, readability and GPU delivery.
Measure CPU/RSS, SteamVR frame timing and stream bitrate/loss at zero, one and four
screens before accepting M2. Automated tests do not establish these hardware gates.

This increment uses bounded mapped SHM frames with Vulkan textures and raw fallback;
DMA-BUF remains open. Resolution changes still drop the affected monitor until the
next SteamVR session. Managed virtual-output controls, desktop clicking/typing, named layouts, a
headset Screens module, curvature and actual attachments are not implemented here.

November 16 follow-up: the first multi-monitor build rejected the user's portal
metadata before starting capture. Its unique-ID requirement incorrectly treated
optional metadata as mandatory. Helper revision 3 adds the fallback chain above,
checks duplicates over the entire selection so reordered streams cannot steal
another monitor's identity, and exposes bounded `capture_sources` diagnostics.
The PC Screens view now displays session errors even when there are no monitor
cards. The active failed helper retains its connection until the user normally
restarts SteamVR to load the corrected binary.

Revision 4 follow-up: the next live diagnostic showed the selected streams were
one 3440×1440 physical monitor (`source_type=1`) and one 2560×1440 portal-created
virtual monitor (`source_type=4`), both with mapping names. Revision 3 rejected
the virtual stream and failed the entire capture before either display could
render; optional identity fallback alone did not fix this selection. Revision 4
accepts both display types, requests only display capabilities the portal advertises,
and carries the actual physical/virtual kind through status and docking snapshots.
Regression tests reproduce that mixed selection with missing IDs, a restored
session in reverse stream order, independent controls and one OpenVR connection.
Portal creation/consent and teardown remain owned by the desktop portal; a dedicated
Add/Remove Virtual Monitor UI, resolution presets and M3 cleanup/soak acceptance
are still open. Normal SteamVR restart is required to load the staged helper.
