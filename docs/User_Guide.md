# FrameWork User Guide

FrameWork runs on Steam Frame. Its optional PC Companion can configure the headset over SSH and adds desktop utilities and monitor streaming. The examples in this guide use a connected Frame’s live configuration as shown in the PC app. Private details are covered in black.

- [Installation and pairing](#install-on-steam-frame)
- [Panel, apps and folders](#panel-apps-and-folders)
- [Command Bar, Bracers and Visor](#command-bar)
- [Modules and customization](#modules-and-customization)
- [PC utilities and Monitors](#pc-utilities)
- [Configuration, backups and updates](#configuration-and-backups)
- [Troubleshooting and removal](#troubleshooting)

## Install on Steam Frame

1. Enable Developer Mode and open Desktop Mode on the Frame. Keep SteamVR running so the installer can check Steam’s interface. A first install builds native helpers on the Frame and uses the compiler and Qt development libraries available on supported SteamOS setups. The installer names any missing dependency.
2. Download `FrameWork-Frame.run` and `SHA256SUMS` from the same release. The `.run` already contains the Frame archive. [GitHub releases](https://github.com/ZoliSoft/FrameWork/releases)
3. In Konsole, change to the download folder and run as `steamos`, without sudo.

   ```sh
   cd ~/Downloads
   sha256sum --ignore-missing -c SHA256SUMS &&
   bash FrameWork-Frame.run
   ```

   The installer checks the Steam main and bar pages and verifies that Steam’s debugger is limited to loopback. It then checks that the FrameWork service reaches both pages. During an update the Panel may close and reopen as the FrameWork service restarts.
4. In the headset, select the FrameWork octagon in Steam’s bar. It opens the navigation rail. Select a module to slide out the Panel.

The installer enables FrameWork to start automatically with the SteamOS user session. The panel becomes available when Steam’s interface is ready.

If you already use the PC Companion, its **Updates → Versions → Install FrameWork** action can guide an install over SSH. The standalone installer works in a logged-in Frame session without the PC app.

### Set up the PC Companion

The AppImage targets 64-bit x86 Linux with glibc 2.35 or newer, a systemd desktop session, and OpenSSH for connecting to the Frame. It brings its own Python, Qt and prebuilt Monitors helper. For Monitors, the PC still needs a supported desktop portal, PipeWire, Vulkan and SteamVR. See [Monitors](#monitors).

1. Download `FrameWork-PC.AppImage` and `SHA256SUMS` from the same release. From the download folder, verify and run the installer as your desktop user.

   ```sh
   sha256sum --ignore-missing -c SHA256SUMS &&
   chmod +x FrameWork-PC.AppImage &&
   ./FrameWork-PC.AppImage
   ```

   If FUSE is unavailable, run `APPIMAGE_EXTRACT_AND_RUN=1 ./FrameWork-PC.AppImage` after verifying it and making it executable. An existing companion installation keeps its settings and pairing. Older releases provide a source archive with `pc/install-pc.sh`, which uses the system Python and PySide6.

2. Open **FrameWork PC** from the desktop app menu. Choose **Settings → PC App → Frame Connection**. Keep the PC and Frame on the same network and the Frame awake.
3. Select the discovered Frame or enter its SSH address. Approve the SteamOS pairing request on the Frame, or use **Use a Password** if you’ve enabled SSH and set a password on SteamOS. Compare the displayed SSH fingerprint with the one on your Frame before trusting it.
4. Use **Systems** to edit the Panel, Bar, Bracers, Visor or Monitors. The Command Bar preview reflects offline edits. To give the settings the whole window, select the handle half-way down the VR Preview's left edge: the preview slides away to the right and the handle stays at the same height against the window's right edge. Select it again to bring the preview back. The app remembers your choice. The companion also keeps screenshot and VRChat settings in **Tweaks** and sends changes when the Frame reconnects. **Settings → General** contains shared settings. **Settings → PC App** contains connection, directories, backups and other workstation controls. **Updates** lists the installed versions under the update check. **About** has the license and third-party notices (the copies installed with the app, so they open offline) and the repository.

![The PC companion Dashboard showing a connected Frame](images/dashboard.png)

The app's tabs sit on their own band at the top, with the open tab's sub-tabs (Systems' parts, Settings' two) under them, so they stay put whichever tab is open. To change the tabs' order, open the padlock at the band's right end (or right-click the tabs), drag the tabs, then close the padlock again. The Dashboard shows connection and battery status and can show more modules. The **>_** button in the Connections card's header (**Open Terminal**) opens this PC's own terminal app signed in to the Frame over SSH, with the same key and host check the PC app uses. It is a full shell with your Frame user's rights, so take care with `sudo` there. Use **Add Widget**, drag cards by their top grips, and resize from a lower corner. Right-click a card to refresh it, collapse it or remove it from the Dashboard. With **Keep Running in the Tray** enabled, closing the window leaves the tray available. The PC app keeps the Frame’s last theme when the headset goes offline. Supported offline changes are queued on the PC and sent when the Frame reconnects. Live readings and actions need a connection.

Under **Settings → PC App → This App**, turn **Start on Login** on to launch the app when you sign in. **Start Minimized** starts it in the tray, or minimizes the window if your desktop has no tray. Both settings are on by default after a fresh install. Opening FrameWork from the application menu brings the window up.

### Set up the PC Companion on Windows

`FrameWork-PC-Setup.exe` installs FrameWork PC on Windows 10 (1809 or newer) or 11, x64. It brings its
own Python and Qt and installs for your account. It needs administrator approval only for the two
optional steps: the firewall rule and virtual monitor support. Everything in the PC app works on
Windows, Monitors included.

**Requirements.** The **OpenSSH Client**, to connect to the Frame. Windows 11 includes it. On Windows 10,
add it under **Settings → Apps → Optional features → Add a feature**, then check `ssh -V` in a new
PowerShell window. Keep the PC and the Frame on the same trusted private network.

1. Download `FrameWork-PC-Setup.exe` and `SHA256SUMS` from the same release into one folder. In
   PowerShell, from that folder, check the download; it prints `OK`:

   ```powershell
   $line = Select-String -Path SHA256SUMS -Pattern ' FrameWork-PC-Setup.exe$'
   $expected = ($line.Line -split '\s+')[0]
   if ((Get-FileHash FrameWork-PC-Setup.exe -Algorithm SHA256).Hash -eq $expected) { 'OK' } else { 'MISMATCH: do not run it' }
   ```

2. Run the setup. It is not code-signed, so SmartScreen may say it "protected your PC". Choose
   **More info → Run anyway**, but only for a file whose checksum matched.
3. Choose the options:
   - **Start FrameWork PC in the tray when I sign in.** Change it later in
     **Settings → PC App → This App → Start on Login**.
   - **Let the Frame reach FrameWork PC on private networks.** Adds an inbound firewall rule for
     TCP 47621 on private networks. Without it the app still works, but the Frame cannot send
     screenshots, clipboard text or files to the PC. If Windows asks whether to allow **Python**
     through the firewall, allow it on **Private networks** only.
   - **Install virtual monitor support** (off unless ticked). Installs
     [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) 24.12.24, so
     **Add Virtual Monitor** can make monitors that exist only in VR. The driver is signed by
     SignPath Foundation; the setup trusts that certificate only while the driver installs. Without
     it, Monitors shows your PC's own displays.
4. Leave **Start FrameWork PC** ticked on the last page, then pair as in steps 2 and 3 above.

FrameWork PC installs to `%LOCALAPPDATA%\Programs\FrameWork PC`. Settings, the pairing and logs
are in `%LOCALAPPDATA%\framework-pc`, and your files in `Documents\FrameWork`. Updates from
**Updates** install beside the running version, which keeps working until you choose **Restart
FrameWork**; if an update fails partway, the version you had stays in use.

To uninstall, open **Settings → Apps → Installed apps → FrameWork PC → Uninstall**. It removes the
app, its sign-in entries and, after approval, the firewall rule and the virtual monitor driver. It
asks whether to remove your settings and pairing too. `Documents\FrameWork` is always kept.

## Panel, apps and folders

![Panel controls and live Frame configuration in the PC companion’s VR Preview](images/panel.png)

| Action | Control |
| --- | --- |
| Open or close | Select the FrameWork octagon in Steam’s bar. Select a rail button to open its module. Select it again or use the module’s close control to fold the Panel back to the rail. |
| Move, resize or dock | Grab the top handle to move or the corner to resize. Drop the Panel beside a window to dock where supported. Use **Fit** in Panel settings to adjust the gap or reset its placement. |
| Add an app or a folder | Open **Apps**, select **+**, then choose **App** or **Folder**. Pick a destination for the app and optionally give it a display name. |
| Organize | Use the padlock to the left of **+** in Apps (on the PC, the lock in the VR Preview's header). Drag tiles to reorder or drop them on folders to move them. Hold an app tile to open its settings. Use the trash target to remove its assignment. |
| Reorder modules | Open the same padlock, or on the PC the lock in the VR Preview's header, then drag a rail button up or down. Close the lock when done. |
| Hide assigned Steam icons | In Panel settings, open **Behavior** and enable **Hide Original Icons**. It starts off. Turn it off to restore the original icons. |
| Bring back an item you ignored | In Panel settings → **Behavior**, expand **Ignored Apps** and select **Restore** next to the entry. |

Select an open app to bring it forward. A program from Steam’s launch menu can still be launched when closed. A tile for a transient window may be unavailable when that window is closed. Controller trigger selects items, the thumbstick scrolls, and text fields use SteamVR’s keyboard.

## Command Bar

Use **Settings → Systems → Bar** on the Frame or **Systems → Bar** in the PC app. Panel, Bar, Bracers and Visor settings each have three tabs, so there is less to scroll. For the Bar, **Buttons** chooses which controls appear, **Fit** sets their sizes and where the Bar docks, and **Behavior** decides what happens to Steam's own bar. Detach the Bar to move and resize it separately. Use **Return Command Bar** in Bar settings to recover it to the Panel.

The Bar can show battery and clock, audio and microphone controls, Steam notifications, and streaming controls and readings. Available actions depend on the current devices and streaming session. Marking notifications read or stopping streaming changes Steam state.

![Bar settings and preview from the connected Frame](images/bar.png)

## Bracers

Use **Settings → Systems → Bracers** on the Frame or **Systems → Bracers** in the PC Companion. Each arm can have its own fit and buttons.

1. Under **Enable Bracers**, turn on the **Left** or **Right** Bracer, or both. Select an arm's tile to choose the Bracer you are setting up; the tile you are editing is highlighted.
2. Use **Fit** to position and size the Bracer. Under **Easy Setup**, **Copy Primary to Secondary** places the other arm's Bracer as the mirror image of this one; buttons and behavior stay as they are.
3. Open **Buttons** to lay out the eight rails. **FrameWork Button** (the launcher) is at the top of the layout. The rails are listed Top, Top Inner, Inner, Bottom Inner, Bottom, Bottom Outer, Outer, Top Outer; buttons without a place of their own fill the Top rail first, from the wrist. With the Bracer unlocked, drag a rail's name to reorder the list (or focus it and press Alt+Up or Alt+Down); the order is kept for both arms.
   - Select a button to open its settings under its rail: its rotation, and a trash can to remove it. Then select an empty slot to move it there, or drag it onto a slot.
   - Select an empty slot to add a button there. Choose a module, a **Quick Action** (such as passthrough, mic mute, media keys, screenshot or recenter), or one of **Your Own** commands. Hover over a choice to see what it does.
   - **New Command** adds your own command: give it a name and the command to run, such as an app to start. It is saved with the Controls module's commands, so the aux button can use it too.
   - Right-click a button for its options or to remove it, or an empty slot to add a button there. In the VR Preview, right-click a button to remove it.
   - **All Button Rotation** turns every button. At 0 they stand upright.
4. Use **Panel** to set the wrist Panel's size and text. Use **Behavior** to set retraction.
5. In the headset, press the FrameWork button on the Bracer to extend or retract it. A module button opens that module above the arm; an action button runs at once. To arrange it by hand in the headset, open the lock on **Edit Bracer**. On the PC, the lock is in the VR Preview's header.

![Bracer rail editing and preview from the connected Frame](images/bracer.png)

## Visor

Open **Settings → Systems → Visor** in the headset or **Systems → Visor** on the PC. Enable the Visor, then use its tabs (they show only while the Visor is on): **Modules** chooses its cards and sets their placement, opacity and visibility; **Fit** sets its distance and edges; **Behavior** holds Look (eye tracking) and the button chord. Modules start folded; the chevron beside a module's name opens or folds its options, and each stays as you left it. Visor content stays fixed in your field of view. To arrange cards in the headset, open the lock on **Move Modules**. On the PC, use the lock in the VR Preview's header, then drag cards on the map.

On the PC, the Visor's VR Preview is a map of your view. Each module is drawn as the headset shows it (the clock's time, the battery, the Command Bar, the Panel's button) where the headset puts it. Drag a module to place it, or drag the side of a Look module's shaded zone to resize the zone. A module's outline is solid when it always shows, dashed when it shows while interacting, and dotted when it shows on a look. The dashed lines through the middle mark straight ahead; the faint grid is every 10°. The tags on the Visor's edges give how far each edge is from the middle of your view, in degrees.

- Choose **Bind** and press the controller buttons together, then release them. Hold this **interaction chord** to bring up the input state and point at the Visor. Use the same chord to turn it off. The settings show the current buttons and hold time.
- Set a card’s visibility to **Look** to reveal it with gaze. Enable eye tracking and calibrate before relying on gaze: the state shows beside **Calibration**. **Calibrate** runs 25 targets (about 45 s); **Quick Check** runs 5, for after putting the headset back on. **Reset** asks for a second press (**Confirm Reset**) before it clears the calibration. **Look Zone**, **Look For** and **Stays For** change the trigger area and timing.
- The Visor’s FrameWork button can open its own Panel. The dashboard Panel and the wrist Panel are independent surfaces.

![Visor settings and fixed-in-view card preview from the connected Frame](images/visor.png)

## Modules and customization

In the headset, **Settings** has four tabs: **General**, **Systems** (Panel, Bar, Bracers, Visor and Monitors, each with its own tab), **Updates** and **About**. When a system is turned off, its settings hide until it is on again. Turn modules on and off under **Modules** in the Frame’s **Settings → Systems → Panel** or the PC app’s **Systems → Panel**. Enabled modules can appear on the Panel rail and be assigned to Bracer buttons where supported. **Monitors** is there too: while it is on, the Monitors module holds its own setup. The Frame’s **Settings → About** has the installed version (with **Exit FrameWork**), the license and third-party notices to read in place, and where the source is. On the PC, the versions and **Exit on Frame** are under **Updates → Versions**, and **About** has the license, notices and source.

| Module | What it does |
| --- | --- |
| Apps | Organizes Steam apps, folders and launch targets. |
| Customization | Changes themes, optional system-wide colors, keyboard appearance, startup videos and splash images. |
| Controls | Maps supported aux-button presses, controller knocks and headset taps. Test one binding at a time and calibrate knocks in the Controls module. |
| Diagnostics | Shows Frame readings, performance and conflicts. Use it with **Utilities → Pull Logs** when investigating a failure. |
| Devices | Shows device connection status. |
| Cooling | Shows fan and temperature readings. **Stock** uses Valve’s fan control. Custom fan profiles require the optional privileged Cooling controller. |
| Tweaks | Exposes supported SteamVR options, including streaming and eye-tracking settings. Some headset-side settings apply only during streaming or to the next stream. |
| Monitors | Manages streamed physical and virtual PC displays on supported Linux systems. |

In **Customization**, selecting a theme previews it; the save button applies it. This works the same in the headset and on the PC. While the Frame is away, the PC keeps theme changes and sends them when the Frame reconnects. **Edit Theme** groups each theme’s colors by what they paint: FrameWork and SteamVR, FrameWork controls, the keyboard, and the Room View tint. The PC app and FrameWork surfaces follow the active palette. **Apply System-Wide** extends a supported theme to more Steam surfaces. The **Keyboard** settings configure SteamVR’s keyboard styling. Select **Off** to return that keyboard to its usual appearance. Place custom startup WebM videos or splash PNGs in the applicable configured folders, then preview and select them in Customization.

![Customization settings showing the active Frame theme](images/customization.png)

The optional Cooling controller is installed separately and requires sudo. Install it on the Frame with
`sudo bash ~/.local/share/framework/current/tools/install-cooling-root.sh`. If you use it, select
**Stock**, then restore Valve’s stock fan service before uninstalling FrameWork:

```sh
sudo bash ~/.local/share/framework/current/tools/install-cooling-root.sh --restore-stock
```

## PC utilities

In **Utilities**:

- Use **Send to Frame** or **Get from Frame** to move text between clipboards.
- Browse with the path bar above each file list. It shows the folder you are in: type any folder and select **Go** (or press Enter) to open it, select the up arrow to go to the folder above, or select the house to return to that side's FrameWork folder (the Root Folder in Settings). On the Frame, new folders and deletions are kept to your home folder.
- Each side opens on its Transfer folder, which **Settings → PC App → Folders** sets. Use the arrows to copy selected files. **Cancel** saves the partial transfer, **Resume** continues it, and the SHA-256 check runs before the destination is replaced. When a filename already exists, choose **Replace**, **Keep Both** or **Skip**.
- Use **Pull Logs** to collect a ZIP of PC and Frame diagnostics. Review it before sharing.
- Right-click in a file list to **Open** a folder, send the selected files to the other side, **Copy Path**, **Delete**, make a **New Folder** or **Refresh**.

### Monitors

With SteamVR closed, open **Systems → Monitors** in the PC app. At the top of the page, turn on **Monitors**: one switch for the Frame's Monitors module and this PC's capture service together. **Start Monitors with SteamVR** and **Default Frame Rate** (for monitors set to Auto) then appear below it. Turning **Monitors** off stops the capture service and its start with SteamVR too, and hides those settings. If the two ever disagree (for example after a failed change), a **PC Capture Service** row offers **Start** or **Stop** to put it right. The rest of the page arranges and tunes each monitor, as the Monitors module does in the headset. In the headset, the same switch is under **Settings → Systems → Monitors**. Start SteamVR and streaming, then open the Monitors module. Approve the desktop portal’s sharing and input requests for the displays you want to use.

**Display Arrangement**, beside the Monitors settings where the other Systems tabs show their VR Preview, shows the PC’s displays as KDE Plasma’s or Windows’ display settings place them, virtual monitors included. Open the lock in its header to move them, then drag a display beside another, for example your monitor in the middle with a virtual monitor on each side. Displays snap to each other’s edges and middles and never overlap. Where you let go over another display, the dashed outline shows where it will land. The pointer crosses from one display to the next where they meet. **Undo** puts back the last change. Click a display to choose it; for a monitor FrameWork shows, that also chooses it in the settings beside it, and choosing a monitor there highlights it here. This works with SteamVR closed and the Frame away. On other Linux desktops, arrange displays in the desktop’s own settings.

**All Monitors** lists every monitor on one line: its resolution (and a display's refresh rate) and the frame rate it is sent at in VR. The star marks the primary monitor, which gets the first share of the capture budget; select another monitor's star to make it the primary. The trash can removes a monitor (select it twice to confirm). Select a line to set everything else about that monitor under the list: visibility, resolution, frame rate, size, curvature, tilt and linking. **Add Virtual Monitor** makes another, and **Choose Monitors…** (**Restore Removed Monitors** on Windows) picks the PC's displays again.

With SteamVR closed, the list also shows the PC's own displays (on KDE Plasma, with their resolutions), virtual monitors that will be made when SteamVR starts, and displays you removed, each with **Restore**. You can make one of the PC's displays the primary monitor before FrameWork has shown it. Changes apply when SteamVR next starts. A virtual monitor's resolution is kept for when it is made, and a PC display's changes at once. Linking needs the monitors in view, but you can still unlink. On Linux, **Choose Monitors…** opens the PC's sharing dialog the next time SteamVR starts. In the PC app this all works with the Frame away or not streaming. In VR, use the monitor handles and header controls to arrange, lock, hide, link or curve displays. Use **Bring In Front of Me** to recover a display that is out of reach. On Linux, virtual displays and controller input depend on the compositor, desktop portal and input stack. To turn the feature off, disable both integration and capture. Quit SteamVR normally to release the helper’s remaining resources.

On Windows there is no sharing prompt: Monitors shows every display when SteamVR starts. A display you remove stays away until **Restore Removed Monitors**. **Add Virtual Monitor** needs the installer's **Install virtual monitor support**. Each virtual monitor joins your desktop while Monitors shows it and leaves when SteamVR quits. Pointer and keyboard input can't reach windows that run as administrator (Windows blocks this), so use the PC for those.

## Configuration and backups

![PC Companion settings with private details covered](images/pc-settings.png)

| Data | Default location |
| --- | --- |
| Frame layout, modules and theme | `~/.config/framework/layout.json` on the Frame. Configuration recovery uses a previous valid copy if available. |
| Panel placement | `~/.config/framework/native_panel.json` on the Frame. Use **Reset Panel** to return to the default placement. |
| PC Companion preferences | `~/.config/framework-pc/gui.json` on Linux. Use **Settings → PC App** to change them. |
| User files | `~/Documents/FrameWork` on each device. Set the roots under **Settings → PC App → Folders**. |

The default content directories are `Transfer`, `Logs`, `Boot_Videos`, `Splash_Images` and
`Screenshots`, where applicable. Use **Back Up Configuration** or **Restore Backup** in PC
Companion settings. The backup ZIP goes under `Backups` in the PC content root. You can back up
the PC alone while the Frame is unavailable. Keep pairing files and local credentials private.

The PC app uses SSH to reach the Frame’s local configuration service. The Frame checks the
paired PC’s certificate for companion requests. Steam UI integration runs on the Frame itself.
The PC app displays saved configuration when the Frame is away and uses the live connection for
requests such as file transfers, clipboard sharing and health readings.

### Update FrameWork

![The PC companion’s Updates page](images/updates.png)

- On the PC, open **Updates**: checking and the channel come first, then **Versions**: what the Frame and this PC run. On a Frame that has never had FrameWork, the Frame's row offers **Install FrameWork**. Once FrameWork has been seen on it, the row offers **Reinstall**: it first reads what the Frame has (its version, service and free space), runs the readiness check, then installs again with your settings kept. Tick **Clean install** to rebuild every native helper and remove older installed versions; if the Frame cannot rebuild them, nothing is changed. Choose **Stable** or **Beta**. **Check for Updates** compares the two installed versions separately; **Status** then says **Fully up to date** or what is available. **What’s New** shows the changes for the offered version. A PC update stages its files before asking you to restart the app.
- In the headset, open **Settings → Updates**. **Check for Updates** sits beside **Status**. Check, download, then confirm the install. The FrameWork service restarts and the Panel reopens when ready.
- If an update cannot be downloaded from the Frame, use the PC Companion or download the standalone installer from the release page.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| The Panel doesn’t appear | Keep SteamVR and its dashboard running. Run the Frame diagnostic below, then check whether you can reach the navigation rail from Steam’s bar. |
| PC Companion says the Frame is unavailable | Wake the Frame. Check the network and SSH address in **Frame Connection**. Use the connection wizard if SSH access hasn’t been established. |
| Installer fails preflight | Read the reason it reports. Run it from the logged-in Frame Desktop Mode session as `steamos`. Keep Steam’s debugger on loopback. |
| Monitors cannot capture or accept input | Check both Monitors switches and the desktop portal permissions. Verify the streaming session and see the Monitors requirements. |
| A fan conflict is reported | Return to **Stock** and verify which service owns fan control before changing Cooling. |
| Windows: the Frame cannot reach the PC | Check Windows Defender Firewall for an inbound rule allowing TCP 47621 on the **Private** profile, and that the network is set to **Private**. Run the setup again to add the rule. |
| Windows: connecting to the Frame fails at once | Check `ssh -V` in PowerShell and add **OpenSSH Client** if it is missing. |
| Windows: **Add Virtual Monitor** does nothing | Check that **Device Manager → Display adapters** lists **Virtual Display Driver**. If not, run the setup again with **Install virtual monitor support** ticked. |
| Windows: a virtual monitor stays after SteamVR crashed | The next SteamVR session removes it, or turn it off in **Settings → System → Display**. |

For an installed Frame, run these in the Frame terminal:

```sh
python3 ~/.local/share/framework/current/frameworkctl.py doctor
systemctl --user status framework.service --no-pager
journalctl --user -u framework.service -b -n 80 --no-pager
```

To stop it temporarily, run `systemctl --user stop framework.service`. Select **FrameWork** from the Frame’s app menu or run `systemctl --user start framework.service` to bring it back. On a Linux PC, `systemctl --user status framework-pc.service framework-pc-gui.service` checks the companion and tray. On any PC, **Utilities → Pull Logs** collects the PC and Frame logs into a ZIP; the Windows setup writes its own log to `%TEMP%\Setup Log *.txt`.

### Remove FrameWork from the Frame

Download `uninstall.sh` and `SHA256SUMS` from the same release. Verify the download, then run `bash uninstall.sh` as `steamos`. This removes the user service and installed files and preserves your layout and pairing. If you installed the optional Cooling controller, restore Valve’s stock fan service first. [Release assets](https://github.com/ZoliSoft/FrameWork/releases) · [Cooling controller](#modules-and-customization)
