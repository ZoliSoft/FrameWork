# FrameWork

**Current branch** · v1.1.1-beta.13

I built FrameWork to make the things I use most on Steam Frame easier to get to - I wanted somewhere to keep the apps I actually use, a way to reach quick controls without hunting through menus, and room for my PC screens when I’m in VR. Most of the systems that I found available online where single applications that solved one problem, but I didnt want to run mutliple apps to get things how I wanted, and I found the built in Steam options limiting. You can set up as much of it as you like and put each piece where it feels right for you.

[Panel and quick controls](#the-panel-and-command-bar) · [Bracers and Visor](#bracers-and-visor) · [PC and monitors](#the-pc-companion-and-monitors) · [Installation](#get-started)

## The Panel and Command Bar

Press the **FrameWork Portal Button** in Steam’s bar to open the navigation rail. Pick a module to slide the Panel out, then tap its button again to fold it back. Grab the top to move the Panel, grab the corner to resize it, or dock it beside a supported window.

**Apps** is where you build your own custom launcher. Use **+** to add an app or make a folder. Use the padlock to the left of **+** to unlock the layout and drag tiles into place, or hold a tile to rename or remove it. Selecting an open app brings it forward. Programs from Steam’s launch menu can still be launched after you close them. If your layout is how you want it, **Hide Original Icons** can tuck away the Steam bar icons you’ve already assigned.

The **Command Bar** puts the clock, battery, sound, microphone, notifications, and streaming controls within reach. Pick the controls you use, then leave the Bar with the Panel or detach it and give it a spot of its own.

![The connected Frame’s Apps panel and navigation rail in the PC preview](images/panel.png)

## Bracers and Visor

**Bracers** give you a set of buttons on either wrist. Set up each arm separately, adjust the fit, and choose which modules go on the eight rails. Press the FrameWork button to extend the controls, then open a module above your wrist. You can have the Bracer tuck away after a delay or when you turn your wrist out of view. Set up the layout in the headset or under **Systems → Bracers** on the PC.

The **Visor** is for things you want in your field of view, like the clock, battery, or frame timing. Choose where each card sits and how visible it is. With eye tracking set up, use **Look** to show a card when you look toward it. You can tune the area that triggers it, how long you need to look, and how long it stays. Use the button chord shown in Visor settings when you want to interact with the controls.

![A Bracer layout and its live preview](images/bracer.png)

## Customization options

- **Appearance.** Preview a built-in theme like Classic or HEV, or make your own. You can also style the SteamVR keyboard and use custom startup videos or a splash image, custom keyboard colorization based on the theme, and likely more to come.
- **Controls.** Map supported presses of the aux button, controller knocks, and headset taps to actions. The Controls module lets you calibrate knocks before using them.
- **Devices**  Lets you check device connections and manage Bluetooth devices
- **Diagnostics** An area to review temperatures, fan readings, and performance measurements in a single pane.
- **Cooling** Gives granular fan controls - **Stock** uses Valve’s fan control, and there are a few fan curves built in. Custom fan profiles use the separately installed Cooling controller.
- **Tweaks.** Find supported SteamVR, streaming, and eye-tracking settings in one place. Some stream settings apply when you start the next stream.

Enable the modules you want in **Settings → Panel** on the Frame. On the PC, use **Systems → Panel**.

## The PC Companion and Monitors

The optional **PC Companion** gives you a larger view of your setup. Open **Systems** to edit the Panel, Bar, Bracers, or Visor alongside a live preview. The Dashboard shows your Frame’s connection and battery, and you can add the cards you check most. The app keeps the last theme and saved settings available when the Frame is away. Supported offline edits go through when it reconnects.

**Utilities** lets you send clipboard text and files either way. You can cancel a transfer and resume it later. FrameWork verifies the file with SHA-256 before replacing the destination. Use **Pull Logs** to collect PC and Frame diagnostics, or **Back Up Configuration** in PC Companion settings to save a copy of your setup.

If you stream from a supported Linux PC, **Monitors** lets you bring physical or virtual displays into VR, move them around, curve them, or link them together. With SteamVR closed, turn on **Frame Integration**, **PC Capture Service** and **Start Monitors with SteamVR** in the PC app's **Systems → Monitors**, start streaming, then open Monitors and approve the desktop sharing prompts. **Bring In Front of Me** is handy if a display ends up somewhere you can’t reach. [Monitors requirements](User_Guide.md#monitors)

I’ll be working over time to bring these systems to Windows. I’ve tested the PC Companion with a connected Frame on CachyOS and checked the installer on Ubuntu 22.04. I’ll use feedback from other Linux setups to see what needs work.

![FrameWork PC Dashboard connected to a Steam Frame](images/dashboard.png)

## Get started

**On Steam Frame.** Enable Developer Mode, open Desktop Mode, and keep SteamVR running. Download `FrameWork-Frame.run` and `SHA256SUMS` from the same release. In Konsole, open the download folder and run these as `steamos` without sudo. [GitHub releases](https://github.com/ZoliSoft/FrameWork/releases)

```sh
sha256sum --ignore-missing -c SHA256SUMS &&
bash FrameWork-Frame.run
```

**On Linux.** Download `FrameWork-PC.AppImage` and `SHA256SUMS` from the release page. Verify the file, make it executable, and run it as your desktop user. It installs the companion and Monitors helper in your home folder. Open **FrameWork PC**, go to **Settings → PC App → Frame Connection**, and approve the pairing request on the headset. [PC requirements and pairing steps](User_Guide.md#set-up-the-pc-companion)

**On Windows.** Download `FrameWork-PC-Setup.exe` and `SHA256SUMS`, verify the file and run it. It installs FrameWork PC for your account with its own Python and Qt, and can add a firewall rule for the Frame and virtual monitor support for Monitors. [Windows installation](User_Guide.md#set-up-the-pc-companion-on-windows)

Use **Updates** in the PC app or **Settings → Updates** on the Frame to choose **Stable** or **Beta**. Your setup lives separately from the installed app, so you can keep it when updating or reinstalling. The User Guide has the backup, recovery, and uninstall steps. [User Guide](User_Guide.md)

FrameWork is an independent project and is unaffiliated with Valve. Copyright © 2026 ZoliSoft. FrameWork is free software under the [GNU General Public License, version 3 or later](../LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
