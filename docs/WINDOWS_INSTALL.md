# FrameWork PC on Windows

`FrameWork-PC-Setup.exe` installs the FrameWork PC companion on Windows 10 (version 1809 or newer)
and Windows 11, x64. It brings its own Python and Qt, installs for your Windows account only, and
needs no administrator rights except for two optional steps: the firewall rule and virtual monitor
support. Everything in the PC app works on Windows, Monitors included.

## Requirements

- **OpenSSH Client**, to connect to the Frame. Windows 11 includes it. On Windows 10, open
  **Settings → Apps → Optional features → Add a feature** and add **OpenSSH Client**, then check
  `ssh -V` in a new PowerShell window. [Microsoft OpenSSH setup](https://learn.microsoft.com/en-us/windows-server/administration/openssh/openssh_install_firstuse)
- The PC and the Frame on the same trusted private network. SteamVR is needed for streaming and
  the SteamVR settings in **Tweaks**, not for installing.

## Install

1. Download `FrameWork-PC-Setup.exe` and `SHA256SUMS` from the same release into one folder.
   Check the download in PowerShell from that folder; it prints `OK`:

   ```powershell
   $line = Select-String -Path SHA256SUMS -Pattern ' FrameWork-PC-Setup.exe$'
   $expected = ($line.Line -split '\s+')[0]
   if ((Get-FileHash FrameWork-PC-Setup.exe -Algorithm SHA256).Hash -eq $expected) { 'OK' } else { 'MISMATCH: do not run it' }
   ```

2. Run `FrameWork-PC-Setup.exe`. The installer is not code-signed, so Windows SmartScreen may say
   it "protected your PC": choose **More info → Run anyway**, but only for a file whose checksum
   matched.
3. Choose the options:
   - **Start FrameWork PC in the tray when I sign in.** You can change this later with
     **Settings → PC Companion → This App → Start on Login**.
   - **Let the Frame reach FrameWork PC on private networks.** Adds an inbound Windows Firewall
     rule for TCP 47621 on private networks, after Windows asks for administrator approval. Without
     it the PC app still works, but the Frame cannot reach the companion (screenshots sent to the
     PC, clipboard and file pushes from the headset). If Windows later asks whether to allow
     **Python** through the firewall, allow it on **Private networks** only.
   - **Install virtual monitor support** (off unless you tick it). This installs
     [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) 24.12.24
     after Windows asks for administrator approval, so **Add Virtual Monitor** in Monitors can make
     monitors that exist only in VR. The driver is signed by SignPath Foundation. Windows installs
     drivers without asking only from publishers it trusts, so the setup adds that one certificate
     to the computer's Trusted Publishers while the driver installs and removes it afterwards. The
     driver's settings go in `C:\VirtualDisplayDriver`. This option is hidden when the driver is
     already installed. Without it, Monitors shows your PC's own displays.
4. Leave **Start FrameWork PC** ticked on the last page, then pair as below.

## Monitors

Monitors shows your PC's displays in the headset while SteamVR runs. With SteamVR closed, turn on
**Frame Integration**, **PC Capture Service** and **Start Monitors with SteamVR** under **Setup** in
**Systems → Monitors**. Windows asks no sharing
questions: every display is shown, and **Restore Removed Monitors** brings back any you removed.
Virtual monitors join the desktop while Monitors shows them and leave again when SteamVR quits.
Windows keeps them off the desktop otherwise. Controller pointer and keyboard input reach every
window except those running as administrator, which Windows protects from other apps.

FrameWork PC installs to `%LOCALAPPDATA%\Programs\FrameWork PC` and adds **FrameWork PC** to the
Start menu. Its companion service starts when you sign in. Settings, the pairing and logs are in
`%LOCALAPPDATA%\framework-pc`; transfers, screenshots, startup videos and splash images are in
`Documents\FrameWork`.

## Pair with the Frame

Turn on Developer Mode on the Frame, keep it awake, and install FrameWork on it (see the
[User Guide](User_Guide.md#install-on-steam-frame)) or let the PC app install it in step 3.

1. Open **FrameWork PC** and choose **Settings → PC Companion → Frame Connection → Connect**.
2. Select the discovered Frame or enter its SSH address. Compare the SSH fingerprint FrameWork
   shows with your Frame's own. Approve the pairing request on the Frame, or choose
   **Use a Password** if you have set a SteamOS password and enabled SSH.
3. If FrameWork is not on the Frame yet, **Updates → Install FrameWork** installs the matching
   version over SSH.

## Update

**Updates** in the PC app offers new releases on the **Stable** or **Beta** channel. **Update**
downloads the release's `FrameWork-PC-Setup.exe` and installs it beside the running version, which
keeps working until you choose **Restart FrameWork**. Your settings and pairing are kept. If an update
fails partway, the version you had stays in use. Running a newer `FrameWork-PC-Setup.exe` yourself
updates the same way.

## Uninstall

Open **Settings → Apps → Installed apps**, find **FrameWork PC** and choose **Uninstall**. It stops
FrameWork PC and removes its files, Start menu entry, sign-in entries and, after approval, the
firewall rule. It also removes Monitors from SteamVR's startup and takes any virtual monitor off the
desktop. If it installed virtual monitor support, it offers to remove that driver, after approval.
It then asks whether to remove your settings and pairing as well (kept unless you choose **Yes**).
`Documents\FrameWork` is always kept.

## Troubleshooting

- **The Frame cannot reach the PC** (pushes from the headset fail, the PC shows as unreachable on
  the Frame): check Windows Defender Firewall for an inbound rule allowing TCP 47621 on the
  **Private** profile, and that the Wi-Fi or Ethernet network is set to **Private** in Windows'
  network settings. Run the setup program again to add the rule.
- **Connecting to the Frame fails at once:** check `ssh -V` in PowerShell; add **OpenSSH Client**
  as above.
- **"Choose a shorter folder":** the installer takes install folders of up to 100 characters, so
  every file stays within Windows' 260-character path limit. Keep the suggested folder, or pick a
  shorter one.
- **Add Virtual Monitor does nothing or reports an error:** check that **Device Manager → Display
  adapters** lists **Virtual Display Driver**. If it doesn't, run the setup again with **Install virtual
  monitor support** ticked.
- **A virtual monitor stays on the desktop** after SteamVR crashed: the next SteamVR session removes
  it. You can also turn it off in **Settings → System → Display**.
- **Logs:** **Utilities → Pull Logs** collects the PC and Frame logs into a ZIP.
  The installer writes its own log to `%TEMP%\Setup Log *.txt`.

## Validating a build

CI builds `FrameWork-PC-Setup.exe` for every push and checks it on Windows Server
(`tools/windows/smoke-test.ps1`: a silent install, the companion answering, the window opening,
an update over itself and an uninstall). Download it from the run's **Artifacts**
(`FrameWork-PC-Setup`) to test a build before it is released. Builds of the same version install
over each other.

On a Windows 10 or 11 PC without FrameWork PC, check each of these and note the Windows version,
the build and the result:

| Check | Pass when |
|---|---|
| Install | Setup runs without administrator rights; SmartScreen's prompt is the only warning. FrameWork PC is in the Start menu and opens; its taskbar button shows the FrameWork icon. |
| Options | With **Start in the tray** on, signing out and in again starts the tray (and, either way, the companion). With it off, only the companion starts. The firewall option asks for approval once; declining it leaves a working app and a message saying how to add the rule later. |
| Start on Login | The switch in **Settings → PC Companion → This App** matches the option chosen and changes what happens at the next sign-in. |
| Pair and install | Pairing succeeds from a fresh install; **Updates → Install FrameWork** installs on the Frame; the Dashboard, Systems pages, Tweaks and transfers in both directions work. |
| Frame to PC | With the firewall rule, a screenshot taken on the Frame arrives in `Documents\FrameWork\Screenshots`. |
| Update | Installing a newer build while FrameWork PC runs keeps it running; **Restart FrameWork** (or **Start FrameWork PC** at the end of setup) brings up the new version with its settings and pairing; the old version's folder is gone after the restart. |
| Monitors | With **Start Monitors with SteamVR** on, starting SteamVR shows every display in the headset; the pointer clicks and scrolls, and the keyboard types into the PC. Changing a display's resolution in Monitors changes it in Windows. |
| Virtual monitors | With virtual monitor support installed, **Add Virtual Monitor** adds a monitor in **Settings → System → Display** and in the headset; its resolution changes from Monitors; quitting SteamVR takes it off the desktop again. No virtual monitor is on the desktop right after setup. |
| Uninstall | Uninstall removes the app, Start menu entry, sign-in entries and firewall rule; answering **No** keeps `%LOCALAPPDATA%\framework-pc`, **Yes** removes it. A reinstall afterwards finds the kept pairing. |

## Running from source

For development, the companion also runs from a source checkout with Python 3.14 and
`PySide6==6.12.*`: `python -I pc\framework_pc.py` for the service and `python pc\framework_gui.py`
for the app. A source run has no sign-in entries, firewall rule or updates. `python
tools\build_windows.py OUT_DIR` builds the installer on Windows. It needs Visual Studio 2022 or newer
with the C++ x64 tools, and 7-Zip, to build the Monitors helper. It downloads its pinned Python,
PySide6, Qt, OpenVR, Virtual Display Driver, nefcon and Inno Setup into `.cache\windows`.
`--screens DIR` builds only the helper, and `python tests\windows\screens_smoke.py DIR\native` runs it
against a fake OpenVR runtime.
