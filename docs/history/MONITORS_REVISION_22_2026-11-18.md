# Monitors revision 22

## Requested behavior

- The Framework header button toggles the Panel when it is attached to the same monitor group. Closing/reopening retains its side/top position. A button on another group summons the Panel there. Old click counters are not replayed at startup; revision 22 header events also carry their receiving runtime's timestamp.
- The × removes one monitor. First click arms a red icon/outline; a separate second click within four seconds confirms. Timeout, another control, locking or hiding cancels the confirmation. The Monitors module exposes the same red two-click confirmation. The authenticated removal API also requires an explicit confirmation value.
- A separate Eye hides a monitor or linked group. It remains available while placement is locked. Hidden monitors can be shown again in Monitors.
- Vertical bend preserves the center of the stack and its central orientation, bringing both upper and lower outer edges toward the viewer. The selected row no longer determines the adjustment pivot. Linked center edges remain joined, including after carrying, scaling and manual rotation. This forms the requested dome from linked rows with their existing horizontal curvature; individual screens retain their vertically flat surfaces.

## Removal and lifecycle

Removal stops capture and pointer input, removes the saved monitor and its incident links, and frees its active display slot. Managed virtual monitors created with + have independent portal sessions, which are closed on removal. Removing a physical/source monitor from VR never disables a hardware display or closes the other sources sharing its portal session. A virtual source selected within the initial shared portal session is removed from VR and its consumer stream stops; that portal-owned desktop output can remain until the shared session closes. Source exclusions prevent removed initial sources returning automatically on the next session. Choose Monitors clears these exclusions for an explicit new selection.

Render workers retire asynchronously. Persistent overlay handles and their shared Vulkan textures are reused when a new monitor occupies a freed slot. Texture ownership remains with the original uploader/device through VR shutdown. No live PC helper or SteamVR restart is used during installation. Fixtures verify repeated remove/add cycles, removal of the primary source, removal down to an empty workspace, and adding again, with the same overlay count and one OpenVR connection throughout.

When an attached monitor is removed, Framework releases the Panel and Command Bar into free placement rather than leaving them attached to a missing identity. Unrelated monitor and Steam Dashboard attachments remain intact.

## Validation

The focused confirmation, group toggling, removal/reuse and dome geometry tests passed. The full isolated Python and JavaScript suites were run before deployment; final counts and receipts appear below. All VR lifecycle tests use fake interfaces and portal sessions, never another live PC OpenVR client. Hardware/in-headset acceptance remains required.

## Final receipts

- Python: 447 tests across 38 isolated files, zero failed files.
- Native monitor suite: 33 tests passed, including removal/reuse and dome geometry.
- JavaScript: all seven test files passed; both Panel and Bracer confirmation flows are exercised.
- `git diff --check` passed.
- PC installed binary SHA256: `50d3b0b115e994da94a55633d813a6889fceb3c203dd9c84fddee453ef3b4758`.
- Active Frame release: `/home/steamos/.local/share/framework/releases/v1.0.22-monitors-r22-20261119063857-1040906`.
- Frame binary SHA256: `781fdaf9fc1f790784058ec9dd171d7f8cc0951b50da22281ad9e58bd41fdfc9`. The native Frame helper did not require a binary behavior change in this revision; the server, UI and shared control definitions changed.
- Frame payload manifest SHA256: `0a694d3a9f5bfde0eef79963d328ef0dc39c35c4e3e04280904c3461de1ce50c`.
- Prior Frame release: `/home/steamos/.local/share/framework/releases/v1.0.22-monitors-r21-20261119033918-998545`.
- Configuration backup: `/tmp/framework-monitors-r22-config-8dt6ra4n`.
- Only Framework services were restarted. SteamVR and the live PC monitor helper were not restarted; a normal SteamVR quit/start loads helper revision 22.
