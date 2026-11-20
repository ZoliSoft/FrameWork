# Controller Arrange spike

November 17: the [interaction update](MULTI_MONITOR_INTERACTION.md) supersedes
the spike's full-surface grab and scroll resizing below. Current controls use a
top grip, bottom-right resize corner and in-VR lock button, with Panel/Bracer
Screens controls, curvature and up to three portal-created virtual displays.

The user confirmed that the floating monitor updates correctly and Framework/game
input works. Its missing laser was M1's display-only mode. A single-monitor
Arrange spike is implemented, and the user confirmed it works in the headset.
It adds movement/resizing; desktop clicks and scrolling still need RemoteDesktop
input. [Multiple physical monitors and PC Screens controls](MULTI_MONITOR_M2_PHYSICAL.md)
now extend it; actual Panel/Command Bar docking remains open.

## Install and activate

To stage only the Screens helper and control tool, without restarting services or
the running OpenVR client:

```sh
env FRAMEWORK_OPENVR_HEADERS=/tmp/framework-openvr-sdk bash pc/install-screens.sh
```

Use your installed SDK header directory if that temporary development path no
longer exists. The installer builds and atomically stages the executable, leaving
the old process's inode, settings, manifest and connection intact. Quit SteamVR
normally and start it again to load the update. It never launches a helper or
registers an app. First-time installation/enable still follows [M1](MULTI_MONITOR_M1.md).

After the updated helper starts and its monitor is visible:

```sh
python3 ~/.local/share/framework-pc/screensctl.py arrange on
```

SteamVR must be running for this command: Arrange unlocks the connected helper,
not a future session. A stopped helper reports “Screens is not running”; a running
older helper reports that it needs an update and normal SteamVR restart.

- Aim at the monitor to request SteamVR's laser.
- Hold trigger on it and move the controller to carry it. The screen stays upright
  and follows the controller's horizontal turn (yaw).
- Release trigger to drop it.
- Scroll/thumbstick while aimed at it to resize. The desktop keeps its aspect
  ratio and centre. The exact scroll binding depends on SteamVR's controller binding.

Lock the monitor when finished:

```sh
python3 ~/.local/share/framework-pc/screensctl.py arrange off
python3 ~/.local/share/framework-pc/screensctl.py status --summary
```

These commands work in fish and Bash with the default installation path. Substitute
the custom `XDG_DATA_HOME/framework-pc` path when applicable. The CLI checks the
running helper's capability before enabling Arrange; it refuses to write the new
option into an older active helper's settings. Arrange defaults off.

## Behavior and acceptance

The system-wide laser is requested only while a tracked controller aims at the
shown, unlocked monitor or carries it, with a 250 ms edge grace. Locking, hiding,
disabling, tracking loss and recenter release a carried screen. Raw trigger state
backs up a missing mouse-up event, and a drag has a 30-second maximum lifetime.
Passive/hidden mode does not sample controller poses. No OpenVR reconnect is used.

Position, yaw and width are saved atomically to the existing settings. External
hide/disable/lock changes made during a drag are preserved. Every accepted change
also updates the [docking snapshot](MULTI_MONITOR_DOCKING.md), retaining monitor
identity and runtime-space revision. This does not attach the Frame-native Panel
or Command Bar automatically.

In Arrange mode, trigger moves the monitor; it does not click its desktop contents.
Physical mouse/keyboard still control the PC. Corner handles, full rotation,
in-headset Screens controls and desktop interaction remain later work.

In the headset, verify laser appearance, smooth movement, trigger release, scroll
resize, persistence across normal SteamVR restart and input returning when aimed
away or locked. Also check hiding, Dashboard suppression and tracking loss without
a stuck laser. Confirm Framework Panel/Bracer and game controls still work.

Tests use pure movement/resize/gate calculations and fake OpenVR objects. They
cover movement/yaw/limits, resizing, aim-only activation, lost-release recovery,
tracking loss, hide/lock, incompatible-helper rejection, and atomic Screens-only
staging without service restarts. They do not exercise real controllers, capture
permissions, GPU delivery or the user's game.
