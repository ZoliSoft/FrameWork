# FrameWork

**This branch** · v1.1.1-beta.5

I built FrameWork to make the things I use most on Steam Frame easier to get to. I wanted somewhere to keep the apps I actually use, a way to reach quick controls without hunting through menus, and room for my PC screens when I’m in VR. You can set up as much of it as you like and put each piece where it feels right.

[Panel and quick controls](#the-panel-and-command-bar) · [Bracers and Visor](#bracers-and-visor) · [PC and monitors](#the-pc-companion-and-monitors) · [Installation](#get-started)

## The Panel and Command Bar

Press the **FrameWork octagon** in Steam’s bar to open the navigation rail. Pick a module to slide the Panel out, then tap its button again to fold it back. Grab the top to move the Panel, grab the corner to resize it, or dock it beside a supported window.

**Apps** is where you build your own launcher. Use **+** to add an app or make a folder. Unlock the padlock to drag tiles into place, or hold a tile to rename or remove it. Selecting an open app brings it forward. Programs from Steam’s launch menu can still be launched after you close them. If your layout is how you want it, **Hide Original Icons** can tuck away the Steam bar icons you’ve already assigned.

The **Command Bar** puts the clock, battery, sound, microphone, notifications, and streaming controls within reach. Pick the controls you use, then leave the Bar with the Panel or detach it and give it a spot of its own.

![The connected Frame’s Apps panel and navigation rail in the PC preview](docs/images/panel.png)

## Bracers and Visor

**Bracers** give you a set of buttons on either wrist. Set up each arm separately, adjust the fit, and choose which modules go on the eight rails. Press the FrameWork button to extend the controls, then open a module above your wrist. You can have the Bracer tuck away after a delay or when you turn your wrist out of view. Set up the layout in the headset or under **Systems → Bracers** on the PC.

The **Visor** is for things you want in your field of view, like the clock, battery, or frame timing. Choose where each card sits and how visible it is. With eye tracking set up, use **Look** to show a card when you look toward it. You can tune the area that triggers it, how long you need to look, and how long it stays. Use the button chord shown in Visor settings when you want to interact with the controls.

![A Bracer layout and its live preview](docs/images/bracer.png)

## Make it yours

- **Appearance.** Preview a built-in theme like Classic or HEV, or make your own. You can also style the SteamVR keyboard and use custom startup videos or a splash image.
- **Controls.** Map supported presses of the aux button, controller knocks, and headset taps to actions. The Controls module lets you calibrate knocks before using them.
- **Devices, diagnostics, and cooling.** Check device connections, temperatures, fan readings, and performance. **Stock** uses Valve’s fan control. Custom fan profiles use the separately installed Cooling controller.
- **Tweaks.** Find supported SteamVR, streaming, and eye-tracking settings in one place. Some stream settings apply when you start the next stream.

Enable the modules you want in **Settings → General** on the Frame. On the PC, use **Settings → FrameWork**.

## The PC Companion and Monitors

The optional **PC Companion** gives you a larger view of your setup. Open **Systems** to edit the Panel, Bar, Bracers, or Visor alongside a live preview. The Dashboard shows your Frame’s connection and battery, and you can add the cards you check most. The app keeps the last theme and saved settings available when the Frame is away. Supported offline edits go through when it reconnects.

**Utilities** lets you send clipboard text and files either way. You can cancel a transfer and resume it later. FrameWork verifies the file with SHA-256 before replacing the destination. Use **Pull Logs** to collect PC and Frame diagnostics, or **Back Up Configuration** in PC Companion settings to save a copy of your setup.

If you stream from a supported Linux PC, **Monitors** lets you bring physical or virtual displays into VR, move them around, curve them, or link them together. Turn on **Frame Integration** and **PC Capture Service**, start streaming, then open Monitors and approve the desktop sharing prompts. **Bring In Front of Me** is handy if a display ends up somewhere you can’t reach. [Monitors requirements](docs/MULTI_MONITOR_DESIGN.md)

![FrameWork PC Dashboard connected to a Steam Frame](docs/images/dashboard.png)

## Get started

**On Steam Frame.** Enable Developer Mode, open Desktop Mode, and keep SteamVR running. Download `FrameWork-Frame.run` and `SHA256SUMS` from the same release. In Konsole, open the download folder and run these as `steamos` without sudo. [GitHub releases](https://github.com/ZoliSoft/FrameWork/releases)

```sh
sha256sum --ignore-missing -c SHA256SUMS &&
bash FrameWork-Frame.run
```

**On Linux.** Download and verify `FrameWork-PC-<tag>.tar.gz`, extract it, and run `bash pc/install-pc.sh` from the extracted folder. Open **FrameWork PC** and go to **Settings → PC Companion → Frame Connection**. Choose your Frame and approve the pairing request on the headset. The Linux AppImage and Windows installer are in development. [PC requirements and pairing steps](docs/User_Guide.md#set-up-the-pc-companion)

Use **Updates** in the PC app or **Settings → Updates** on the Frame to choose **Stable** or **Beta**. Your setup lives separately from the installed app, so you can keep it when updating or reinstalling. The User Guide has the backup, recovery, and uninstall steps. [User Guide](docs/User_Guide.md)

FrameWork is an independent project and is unaffiliated with Valve. [GPL-3.0-or-later license](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
