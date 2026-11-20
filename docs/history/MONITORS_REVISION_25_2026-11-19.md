# Monitors revision 25 — virtual input, scrolling and floating displays

## Findings

The live helper had one physical and two virtual monitors. Both virtual desktop outputs were called `Virtual-virtual-xdp-kde-steam`, although they occupied different desktop positions. Both captured at 2560×1440 but reported pointer dimensions of 1429×1080. The physical display worked correctly.

The installed KDE portal's [virtual-stream implementation](https://github.com/KDE/xdg-desktop-portal-kde/blob/v6.8.2/src/screencasting.cpp) identifies a newly added output by its name. A second output with the same name can update the geometry of an earlier stream. Its older [absolute-pointer implementation](https://github.com/KDE/xdg-desktop-portal-kde/blob/v6.8.2/src/waylandintegration.cpp) adds that stored geometry's position to the incoming point. The portal frontend also retains the dimensions from Start for bounds checks after a virtual display is resized. These paths cannot safely identify every resized virtual display with duplicated names.

FrameWork compounded this by treating the first negotiated virtual capture resolution as a fixed DPI ratio relative to the portal's earlier size. Later pointer dimensions inherited that incorrect ratio.

## Cursor mapping

- Each capture now has a private session-bus connection. The standard [host portal Registry](https://raw.githubusercontent.com/flatpak/xdg-desktop-portal/main/data/org.freedesktop.host.portal.Registry.xml) associates it with `org.framework.Screens` or `org.framework.Screens.Virtual1` through `Virtual8`. Installers provide matching hidden application entries with clear sharing-dialog names. KDE consequently gives the virtual outputs distinct names. Saved FrameWork managed-slot identities remain stable.
- Restore metadata includes the application identity; tokens associated with the old Steam identity are not reused under the new identity. The user approves the new sharing requests normally. Permission checks are retained.
- On a supported RemoteDesktop portal, input uses its authorized ConnectToEIS connection. Current EIS regions identify each source by mapping ID and supply its current logical size and desktop origin. Laser points are mapped to that region, including after resize or desktop rearrangement. Monitor capture and all input still use the same granted portal session.
- Regions with duplicate mapping IDs are rejected until the compositor supplies a unique active region. Missing regions suppress input and report an explanation instead of moving another monitor's cursor.
- Physical capture without region identifiers retains its legacy portal input path. Virtual displays without the required EIS support remain viewable, but input is disabled with a clear status message. Coordinate-safe virtual input requires libei 1.6 and a compatible portal; these are installed on the reviewed PC.
- Keyboard text/keys, button ownership, releases and physical-mouse handoff are preserved. Handoff uses the current region origin. The main/capture threads synchronize shared geometry reads. Cursor events are sent immediately; region discovery does not add capture-loop latency.

Status adds `input_backend`, `pointer_mapping_id` and `input_error` to each display.

## Scrolling

The internal scroll convention is now positive Y for joystick up, matching Frame content. KDE's legacy portal already negates vertical values internally; the earlier extra inversion reversed the result. Legacy KDE input and EIS input now translate the shared convention at their transport boundary. The generic legacy portal path retains its own sign conversion. Native scroll events and joystick scrolling share the corrected behavior.

## Games and passthrough

The Monitors module, shared with the PC interface, has a per-display **Keep Visible in Games** switch. It uses the saved `pinned` setting. Enabled displays remain floating with the Dashboard closed; disabled ones appear with the Dashboard. New workspaces default to keeping monitors visible. The user's current workspace was set to keep its monitors floating while preserving source identities, layouts and requested rates. Existing show/hide and Stop/Resume Sharing controls still apply.

The helper checks actual overlay visibility and restores a wanted surface if Steam hides it during a scene transition. It retains the existing single OpenVR connection, shared Vulkan device and laser focus gate.

The Frame was configured for `camera.roomViewStyle=3` (Video Translucent). The installed SteamVR Camera UI states that streamed chroma-key content requires Video Opaque instead. **Enable Monitors with Passthrough** selects that supported mode (`4`) through the validated Frame appearance API and enables the selected display's floating setting. It does not turn passthrough on automatically; the normal button/knocks continue to toggle it. The setting remains available in SteamVR's Camera settings.

This is the supported mode identified by Steam's UI, not a measured in-headset guarantee for every game or streaming scene. A worn-headset acceptance pass is still required for simultaneous passthrough, monitor visibility, pointer alignment and scrolling.

## Validation

The isolated EIS fixture runs real libei/libeis client/server IPC. It verifies that two virtual mappings land at different desktop coordinates, current dimensions replace old ones on resize, ambiguous IDs block motion, cursor motion is delivered without waiting for a client poll, and scrolling/buttons/text remain functional. No real pointer input is injected by this test.

The live desktop portal accepted all three tested application identities on distinct private connections. The probe created no capture session. All seven JavaScript test files pass, including game-visibility and passthrough button requests. The full isolated 38-test monitor suite passes; final targeted remote-input, Dashboard/game visibility and controller tests also pass against the final helper. Full Python-suite results and installed hashes are recorded below.

## Activation

Revision 25 is installed at `~/.local/share/framework-pc/native/framework_screens`; the connected revision 23 helper remains capturing until **PC SteamVR exits normally and starts again**. Revision 25 includes revision 24's more responsive lateral/vertical placement. The previous installed binary is retained at `/tmp/framework_screens_before_input_visibility_20261119`.

The Frame's selected release `v1.0.22-bracer-20261119-165713` contains the matching UI and appearance-setting support, along with the earlier bracer and Grip-recovery updates. Its current native overlay is still running the earlier release. Exit SteamVR normally on the Frame, or reboot the Frame, to activate that update. PC companion and GUI services were restarted successfully; their restart did not restart SteamVR or the monitor helper.

After both sides load: approve the renamed FrameWork sharing dialogs, open Monitors and choose **Enable Monitors with Passthrough**, then toggle passthrough normally. Use **Keep Visible in Games** for displays that should remain floating.

## Final receipts

- Python: 476 tests completed successfully, with 20 optional skips in that run.
- Native monitor/capture suite: all 38 tests passed; final targeted remote-input, visibility and controller checks also passed against the final helper.
- Real isolated libei/libeis IPC fixture: passed, including immediate motion delivery, two distinct monitor mappings, resize and ambiguity rejection.
- JavaScript: all seven test files passed. Native compilation and `git diff --check` passed.
- Installed PC helper SHA256: `befae7bf04856e7e592e969727f67bc50b85f84ad573f66ef12dd7a710a7a469`.
- PC deployment and verification: six application/helper file hashes match, nine portal identities are installed, both PC services are active, and the GUI startup journal contains no Traceback, Uncaught or FATAL entry. The authenticated monitor-control API responds. Live helper PID `1333623` remained on revision 23 and continued capturing.
- Frame verification: all 15 files in its updated deployment receipt match. The existing release-22 native overlay remains active, and the deferred activation unit is waiting for normal Frame SteamVR exit.
- Receipts: `/tmp/framework-monitor-input-installed-20261119.json` on PC and `~/.local/share/framework/bracer-update-20261119.json` on Frame.
