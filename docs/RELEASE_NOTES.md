# FrameWork v1.3.1 (stable) · A better AppImage, on more Linux distributions

This one is all about the Linux AppImage. Nothing changes in the headset, on Windows, or in how the PC App looks and works.

## TL;DR

- **Runs on older distributions** - the PC App now installs on Ubuntu 20.04, where it couldn't start before.
- **Monitors starts on AlmaLinux 9 and similar** - it installed there, but never ran.
- **Smaller updates with AppImageUpdate** - it only downloads what changed.
- **The AppImage catalog can show more** - FrameWork's description, links and my Ko-fi.

## Older distributions

FrameWork is built against a fairly recent C library, the part of Linux every program depends on. On a distribution with an older one, the PC App or the Monitors helper couldn't start. The AppImage now brings its own and uses it only where yours is too old. If your system is up to date, everything runs like it did, with your own graphics drivers.

I've tested it on Ubuntu 20.04 and AlmaLinux 9, without a headset or a graphics card. Monitors also needs PipeWire 0.3, so it still can't run on Ubuntu 20.04. Debian 11 doesn't work yet - its graphics libraries are too old for the PC App's web engine.

It also includes a few small X11 libraries Qt needs that some desktops don't install.

## Updating the AppImage

If you keep the AppImage file around, [AppImageUpdate](https://github.com/AppImageCommunity/AppImageUpdate) can update it. Going from 1.3.0 to this build downloaded about 4 MB instead of 249 MB. **Updates** in the PC App works like it always did.

# FrameWork v1.3.1-beta.1 (beta) · A better AppImage, on more Linux distributions

This one is all about the Linux AppImage. Nothing changes in the headset, on Windows, or in how the PC App looks and works.

## TL;DR

- **Runs on older distributions** - the PC App now installs on Ubuntu 20.04, where it couldn't start before.
- **Monitors starts on AlmaLinux 9 and similar** - it installed there, but never ran.
- **Smaller updates with AppImageUpdate** - it only downloads what changed.
- **The AppImage catalog can show more** - FrameWork's description, links and my Ko-fi.

## Older distributions

FrameWork is built against a fairly recent C library, the part of Linux every program depends on. On a distribution with an older one, the PC App or the Monitors helper couldn't start. The AppImage now brings its own and uses it only where yours is too old. If your system is up to date, everything runs like it did, with your own graphics drivers.

I've tested it on Ubuntu 20.04 and AlmaLinux 9, without a headset or a graphics card. Monitors also needs PipeWire 0.3, so it still can't run on Ubuntu 20.04. Debian 11 doesn't work yet - its graphics libraries are too old for the PC App's web engine.

It also includes a few small X11 libraries Qt needs that some desktops don't install.

## Updating the AppImage

If you keep the AppImage file around, [AppImageUpdate](https://github.com/AppImageCommunity/AppImageUpdate) can update it. Going from 1.3.0 to this build downloaded about 4 MB instead of 249 MB. **Updates** in the PC App works like it always did.

# FrameWork v1.3.0 (stable) · Playspaces, FrameWork's own keyboard, and your PC's audio and keys

The biggest update since 1.2.0, and the first with code from someone other than me - thank you to [SolacianAllie](https://github.com/SolacianAllie) for Display Brightness, the Bracer's Audio page and the overlay work.

This is everything from the 1.3.0 betas. I've kept it to the highlights here - the beta sections in the [release notes](https://github.com/ZoliSoft/FrameWork/blob/main/docs/RELEASE_NOTES.md) go into depth on each one.

**Restart SteamVR on the PC once after updating**, so Monitors picks up its new helper.

## TL;DR

- **Playspaces** - save named Room-scale and Seated setups and swap between them. Seated ones can use **Travel Mode** for cars, trains and planes.
- **FrameWork's keyboard has its own panel** - click monitors, move the Panel and use the Bracers while you type.
- **Swipe Typing** - slide across the letters to type a word.
- **PC Keyboard to Frame** - your PC's real keyboard types on the Frame.
- **Mirror Audio** - hear the PC in the headset and on your speakers at the same time.
- **Display Brightness** - a smooth slider in Settings, on the Command Bar and on the Bracer. *(SolacianAllie)*
- **Audio on the Bracer** - headset volume, microphone and Mirror Audio on your arm. *(SolacianAllie)*
- **Room for other apps** - FrameWork only holds SteamVR overlays while it's using them. *(SolacianAllie)*
- **Monitors** - they move more like Steam's, clicks work while you type, and each playspace remembers where they go.
- **Everything stays in step** - change something on the Frame or in the PC App and the other side shows it within about a second.

## Playspaces

The new **Playspaces** module keeps a list of named playspaces - tap one to use it, from the Panel, a Bracer or the Command Bar. Room-scale ones belong to a room, and FrameWork shows them by name once the Frame recognises where you are. Seated ones work anywhere: picking one recenters you, can hide the room's walls, and can switch on **Travel Mode**, Valve's hidden vehicle tracking. That tracks the cabin around you instead of the world, so your view stays put when the car, train or plane turns.

**Back Up Configuration** in the PC App now saves the Frame's rooms too.

## Keyboards

- **Its own panel.** SteamVR hides your controllers from other apps while its own keyboard is up, which stopped monitor clicks and the Bracers while you typed. FrameWork's keyboard doesn't have that problem. Steam's text boxes open it too - games and web views still get Steam's.
- **Type on PC or Frame.** One key next to Space switches where it types.
- **Swipe Typing** is off by default. Turn it on under **Customization → Keyboard → Swipe Typing**.
- **PC Keyboard to Frame** is under **Customization → Keyboard → Your PC**. **Ctrl+Alt+K** on the PC hands the keyboard back.
- **PC text boxes** open the keyboard for you while your PC keyboard is with the Frame.

## Audio and brightness

- **Mirror Audio** is on the Command Bar's Audio card and in **Settings → General**. Pick which PC speakers it uses with **Mirror Device**.
- **Display Brightness** goes from 40% to 125%, and sets SteamVR's own brightness so every slider shows the same value. The Bracer's old **Brightness** button is now called **Brightness Steps** and works like it always did.

## Monitors, Visor and the Panel

- Monitors swing around you as you move them, and tilt to face you. Header buttons no longer flash, and there's one for the keyboard.
- A monitor's **FrameWork button** brings the Panel and Command Bar to it. It still works on a locked monitor when your Panel is docked there.
- Eye tracking calibration fits better - calibrating again gives the best result. The Visor now stays in front of Steam's UI, the Panel and the Bracers.
- The Panel keeps its own size for each place you dock it, and reopens straight away.

## Windows

PC Keyboard to Frame, PC text boxes and the Mirror Device picker are new on Windows in this release. If anything's off there, please [open an issue](https://github.com/ZoliSoft/FrameWork/issues/new/choose).

## Linux

- The User Guide now covers [Steam's launch options](https://github.com/ZoliSoft/FrameWork/blob/main/docs/User_Guide.md#steams-launch-options-on-linux) you need to stream from a Linux PC.
- The AppImage answers `--help`, and carries the description and screenshot for its [AppImage catalog](https://appimage.github.io/FrameWork/) page.

# FrameWork v1.3.0-beta.3 (beta) · Ready for the AppImage catalog

A small one before 1.3.0 goes Stable. Nothing changes in the headset or the PC App.

## TL;DR

- **FrameWork's AppImage catalog page gets a proper screenshot** - the AppImage now says what it is and which picture to show.
- **`FrameWork-PC.AppImage --help`** explains its options.

## The AppImage

FrameWork was added to the [AppImage catalog](https://appimage.github.io/FrameWork/), which takes its screenshot by running the AppImage. Since ours is an installer, the picture came out as a single line of text in a terminal. The AppImage now carries its own description and points to a screenshot of the PC App's Dashboard. The catalog tests Stable releases, so its page changes once 1.3.0 is Stable.

`--help` also used to be treated as a mistake. Now it tells you what the AppImage does and lists what you can run it with.

# FrameWork v1.3.0-beta.2 (beta) · Display brightness, Bracer audio, and room for other apps

This one's special - it's the first FrameWork release with code from someone other than me. [SolacianAllie](https://github.com/SolacianAllie) asked for a proper brightness slider in [#1](https://github.com/ZoliSoft/FrameWork/issues/1), then went and built it in [#2](https://github.com/ZoliSoft/FrameWork/pull/2), along with an Audio page for the Bracer and a fix for FrameWork hogging SteamVR's overlays. Thank you - I really appreciate it. I merged it into the dev branch with a few fixes of my own on top, and everything from it is in 1.3.0-beta.2.

Restart SteamVR on the PC once after updating so Monitors picks up its new helper.

## TL;DR

- **Display Brightness** - a smooth 40-125% slider in **Settings → General → Display**, on the Command Bar and on the Bracer, instead of only stepping through levels. *(SolacianAllie)*
- **Audio on the Bracer** - headset volume, microphone and Mirror Audio on your arm. *(SolacianAllie)*
- **Room for other apps** - FrameWork only holds SteamVR overlays while it's using them, so it no longer crowds out the app you're trying to open. *(SolacianAllie)*
- **Locked monitors keep the FrameWork button** - on the monitor your Panel is docked to, so you can open and close the Panel there without unlocking it.
- **The Panel comes back straight away** - reopening it with a module or Command Bar tool still open used to take a second or two.
- **No more flash under Steam's dashboard** - a monitor's FrameWork button opens the Panel and Command Bar right on that monitor.
- **Linux setup** - the User Guide now covers the Steam launch options you need to stream from a Linux PC, and why the Frame can switch to its streaming refresh rate on its own.

## Display Brightness

*Suggested and built by [SolacianAllie](https://github.com/SolacianAllie) ([#1](https://github.com/ZoliSoft/FrameWork/issues/1), [#2](https://github.com/ZoliSoft/FrameWork/pull/2)).*

The Frame's display brightness used to only step through the levels you set in Controls. Now there's a proper slider, in three places:

- **Settings → General → Display**, on the Frame and in the PC App.
- A **Display Brightness** button on the Command Bar. Tap it for the slider. Don't want it there? Turn it off under **Settings → Systems → Bar**, with the other buttons.
- A **Display Brightness** page on the Bracer (below).

It goes from 40% to 125%, and it sets SteamVR's own brightness, so all three always show the same value - change it in one and the others follow. If a change doesn't go through, the slider goes back to where it really is rather than pretending it worked.

The Bracer's old **Brightness** button is still there, renamed **Brightness Steps**. It works the way it always did, stepping through your levels from Controls, so a Bracer you'd already set up doesn't change.

## Audio and Display Brightness on the Bracer

*Built by [SolacianAllie](https://github.com/SolacianAllie) in [#2](https://github.com/ZoliSoft/FrameWork/pull/2).*

The Bracer has two new pages, **Display Brightness** and **Audio**. Add them like a module: edit your Bracer, pick an empty slot and choose them from the **Modules** list. Press the button once to open the page and again to close it.

- **Display Brightness** is the same slider as above.
- **Audio** has the headset's volume and mute, the microphone's level and mute, and Mirror Audio's volume while you're streaming from a PC that has it. It reads the same audio as the Command Bar, so the Command Bar and its **Audio** button need to be on - the page tells you if they aren't.

## Room for other apps

*Built by [SolacianAllie](https://github.com/SolacianAllie) in [#2](https://github.com/ZoliSoft/FrameWork/pull/2).*

SteamVR only has room for 128 overlays, shared by every app, and a hidden overlay still takes a slot. FrameWork used to make all of its own at startup and keep them for good - two Bracers' worth of buttons and panels, every part of the Visor, the Command Bar's own window, the dock preview and more. With a few other overlay apps running, that could leave nothing for the app you were trying to open.

Now FrameWork makes them when you use them and lets them go afterwards:

- **Bracers** - a Bracer's surfaces go about 10 seconds after you put it away, and come back when you bring it up.
- **The Visor** - its parts exist only while the Visor is on, and its Panel only while that module is.
- **The Command Bar** - its own window exists only while it's detached from the Panel. Docked back on the Panel, it goes.
- **The dock preview** and **the keyboard's grip** - only while you're moving something or the keyboard is showing.

You shouldn't notice any of this, apart from other apps opening when they didn't before. If something of FrameWork's comes back blank or in the wrong place after it's been away, please [open an issue](https://github.com/ZoliSoft/FrameWork/issues/new/choose) - that's the part I'd most like to hear about.

## Monitors

- **Locked monitors keep the FrameWork button.** A locked monitor still shows only its lock, except the one your Panel is docked to (or its linked group): that one keeps its FrameWork button too, so you can open and close the Panel there without unlocking anything. It's the only button that works on a locked monitor apart from the lock, and the bar still won't move the monitor.
- **No more flash under Steam's dashboard.** Opening the Panel with a monitor's FrameWork button used to show the Panel beside Steam's window and the Command Bar under Steam's dashboard for a moment before they jumped onto the monitor. Now the monitor's place is sent first and the Panel opens straight there.

Remember to restart SteamVR on the PC once after updating - Monitors' helper only loads when SteamVR starts.

## Fixes

- **The Panel reopens straight away.** If you closed it with the FrameWork button while a module or Command Bar tool was open, it took a second or two to come back. FrameWork was missing the Panel's new layout while it was closed and waited for a backup redraw. That one goes back to 1.2.1.

## Linux: Steam's launch options

I'd never written down that Steam needs two launch options to stream from a Linux PC: `-pipewire` (so your desktop shows in SteamVR's dashboard) and `-vrlinkforceenable` (VR Link streaming, which you need on a Wayland desktop). The new [Steam's launch options on Linux](https://github.com/ZoliSoft/FrameWork/blob/dev/docs/User_Guide.md#steams-launch-options-on-linux) section in the User Guide shows where they go - on Steam's app menu entry, not a game's launch options.

It also explains something that confused me: with VR Link forced on, Steam on the PC starts SteamVR as soon as its Steam Link dongle reaches the Frame, and the Frame connects to it without you pressing **Start Streaming**. While that stream runs, the Frame uses the refresh rate you picked for PC streaming (108 Hz for me) and goes back to its standalone rate when the stream ends. That's Steam, not FrameWork, and your standalone refresh rate isn't touched.

## Thanks

A big thank you to [SolacianAllie](https://github.com/SolacianAllie) for the suggestion in [#1](https://github.com/ZoliSoft/FrameWork/issues/1) and for building Display Brightness, the Bracer's Audio page and the overlay changes in [#2](https://github.com/ZoliSoft/FrameWork/pull/2). Their commits are in the dev branch's history under their name. If you'd like to contribute too, the [contributing guide](https://github.com/ZoliSoft/FrameWork/blob/dev/.github/CONTRIBUTING.md) is the place to start.

# FrameWork v1.3.0-beta.1 (beta) · Playspaces, a keyboard of its own, and your PC's audio and keys

This one started life as 1.2.2, but by the time I'd added Playspaces, a whole new keyboard and the PC audio and keyboard features, it had grown into a proper feature release - so it's 1.3.0. Restart SteamVR on the PC once after updating so Monitors picks up its new helper.

## TL;DR

- **Playspaces** - save named Room-scale and Seated playspaces and swap between them from the Panel, a Bracer or the Command Bar. Seated ones can use **Travel Mode** (Valve's hidden vehicle tracking) and hide the room's walls.
- **FrameWork's keyboard has its own panel** - you can click monitors, move the Panel and use the Bracers while you type. Steam's text boxes open it too.
- **Swipe Typing** - slide across the letters to type a word, with a strip of guesses above the keys.
- **Type on PC or Frame** - one key switches where the keyboard types.
- **PC Keyboard to Frame** - your PC's real keyboard types on the Frame, and clicking a text box on the PC opens the keyboard typing on the PC.
- **Mirror Audio** - hear the PC in the headset and on your speakers at the same time, and pick which speakers.
- **Monitors** - moving them feels like Steam's, clicks work while typing, header buttons stopped flashing, and each playspace remembers where your monitors go.
- **Eye tracking** - a better calibration fit, and the gaze ring and Visor sit at the right depth.
- **The Panel keeps a size for each place** you dock it, and docking no longer shrinks it.
- **Everything stays in step** - switch something on the Frame or in the PC App and the other side shows it within a second.

## Playspaces

I built Playspaces after someone asked for a travel mode they could use on planes, trains and in the car, and it turned into a proper way to keep more than one setup.

- **Saved playspaces.** The new **Playspaces** module keeps a list of named playspaces. Tap one to use it. The floppy saves, the pencil edits, and a second (red) tap on the trash removes one. Unlock the padlock on **Saved Playspaces** to drag them into the order you want - that's also the order **Next Playspace** and the Command Bar card go through.
- **Room-scale playspaces** each belong to one room. The Frame keeps that room's home and boundary and recognises the room by itself, so FrameWork shows it by name as soon as it knows where you are - no restart needed. A room it hasn't seen shows as **New room** until you save it. If you rescan a room and the Frame gives it a new id, **This Room** (the pin in the editor) ties your playspace to the room you're standing in now.
- **Seated playspaces** work anywhere. Picking one recenters you and sets Travel Mode the way you saved it.
- **Travel Mode** is Valve's own vehicle tracking, hidden in the Frame's tracking driver. It tracks the cabin around you instead of the world, so when the car, train or plane turns, your view doesn't - and you still keep full movement, so leaning works (handy for sim racing). Switching it takes a few seconds while the Frame rebuilds its tracking, so FrameWork spaces switches 20 seconds apart - switching it five times in a row was enough to hang the tracking service in testing.
- **Hide the boundary while seated** (on by default) hides the room's walls while a Seated playspace is in use, and puts them back the way you had them when you switch back.
- **Recenter** is SteamVR's own, the same thing its menu does.
- **Command Bar card.** The Playspace button on the Command Bar now opens FrameWork's own card instead of Steam's pop-up: Recenter, Travel Mode, floor height, New Boundary, and the playspaces you can use where you are.
- **Bracer and Controls.** There's a Playspaces page for the Bracer, and **Next Playspace** and **Travel Mode** actions for Bracer buttons and Controls.
- **Monitors remember their place per playspace.** Each playspace keeps where every monitor was, so switching from your desk to the couch and back puts them back where they belong. A playspace you haven't arranged yet starts with the monitors where they are.
- **Room backups.** **Back Up Configuration** in the PC App now also saves the Frame's rooms - its boundaries, its tracking map and its reference cache. Restoring sends them back to the Frame and puts them in place at the next SteamVR restart, and keeps the files it replaced in case you want them back.
- **Show the play area floor.** While streaming, the PC's SteamVR draws a grey box on the floor for the play area it syncs from the Frame. This switch turns it off (it's a PC SteamVR setting, so it waits until SteamVR is running on the PC if it isn't).
- I never let FrameWork write the playspace itself - on the Frame, SteamVR's own "save this playspace" call moves your home and adds stray rooms, so FrameWork only reads it and uses SteamVR's own Recenter.

## Keyboards

- **FrameWork's keyboard has its own panel.** This was the big one. While SteamVR's keyboard is up, SteamVR hides your controllers from every other app (for privacy), so monitor clicks, moving the Panel and the Bracers all stopped working while you typed. FrameWork's keyboard now shows on its own panel instead, so all of that keeps working.
  - Drag the strip under the keys to move it - it follows your controller and stays level, and the thumbstick pushes it away or pulls it in. It opens next time where you left it.
  - The grip at the strip's right end resizes it (the same as **Size**).
  - It stays open until you press **Hide**, its Bracer button, or Enter in a text box, so **Keep Keyboard Open** is gone.
  - Steam's text boxes and SteamUI's own keyboard button open FrameWork's keyboard too. Games and web views still get Steam's (themed) keyboard, since there's no way to reach those.
  - If FrameWork's keyboard can't show for any reason, Steam's takes over, so you're never left without one.
- **Type on PC or Frame.** A key next to Space shows where the keyboard types - **PC** while you're streaming, **Frame** otherwise - and pressing it switches. Pressing on one of your monitors switches typing to the PC too. When it types on the Frame, it types like a real keyboard plugged into the Frame, so it works in Steam, apps and games (US layout for now).
- **Swipe Typing.** Turn it on in **Customization → Keyboard → Swipe Typing** (it's off by default). Slide from letter to letter and the word types when you let go, with a strip of four other guesses above the keys - tap one to swap. Backspace straight after a swiped word takes the whole word back, and the next word gets its space for you. Keys still type the moment you press them, so tapping feels the same with Swipe on. It knows about 87,000 words, ranked by how common they are, and it learns which guesses you pick.
- **Extra keys.** The keyboard has buttons for where it types (**PC**/**Frame**), whether your PC keyboard is on the Frame, Swipe on/off, and **Hide**. On the full-size layout they sit above the numpad, on the others in a column on the right.
- **PC Keyboard to Frame.** Your PC's own keyboard types on the Frame. Switch it from **Customization → Keyboard → Your PC**, or put **PC Keyboard** on a Bracer button or a Controls action. The PC only takes the keyboard once every key is up, and the **Give-Back Hotkey** in the PC App (Ctrl+Alt+K by default) hands it back. It also comes back by itself after a few seconds if the headset sleeps or the stream pauses - unless you turn on **Keep on Frame**, which keeps it with the Frame until you give it back (keys you type while the Frame is away are dropped, not sent later).
- **PC text boxes open the keyboard.** While your PC keyboard is with the Frame, clicking into a text box on the PC opens FrameWork's keyboard, typing on the PC. On Linux this listens to the desktop's accessibility events - Chromium-based apps like VS Code and Steam need you to log out and back in once after the first time, and the PC App tells you when that's needed.

## Mirror Audio

- **Hear the PC in the headset and on your speakers together.** Turn on **Mirror Audio** on the Command Bar's Audio card or in **Settings → General**, and the PC's sound plays through the headset and a device on the PC at the same time - handy when someone else wants to hear what's going on.
- **Mirror Device.** Pick which device it copies to. **Automatic** is the speakers you were using before VR Link took over. If the device you chose is unplugged, it says it's not connected instead of quietly picking something else.
- **How it works.** On Linux, FrameWork links each app's sound to both outputs through PipeWire, so tools like EasyEffects don't move it around. On Windows it uses SteamVR's own mirror setting and device.
- **The switch can't end up inverted.** Switching quickly could leave the Frame showing the opposite of what the PC was doing. Changes now go to the PC one at a time, in order, and the switch holds the value it's sending until the PC answers.

## Everything stays in step

After Mirror Audio showed off on the Frame while it was on in the PC App, I went through every page that shows something that can be changed somewhere else, so it wasn't just a one-off fix.

- Change something in the PC App - Mirror Audio, PC Keyboard to Frame, PC SteamVR settings, Capture Protection, capture or repair - and the Frame shows it within about a second, instead of at its next check up to 30 seconds later.
- Steam's tray (passthrough, playspace, streaming), Type on PC and the Frame's own SteamVR settings do the same.
- When the Command Bar is shown away from the Panel, it now shows switches correctly too - before, its copy of a switch stayed however it was first drawn.
- Pressing a button or switch and then changing the same thing elsewhere no longer leaves the page showing your old value.

## Monitors

- **Moving monitors feels like Steam's.** The spot you grab stays on your laser, and the monitor swings around you rather than around your hand, tilting to face you as you raise or lower it. The thumbstick pushes it away or pulls it in. Hold Grip to turn it freely - it settles level and square-on to you when you get close, and lets go once you turn past that.
- **Monitor clicks work while you're typing** on FrameWork's keyboard. When Steam's keyboard is the one up (in a game, say), SteamVR hides your controllers from the PC, so FrameWork catches your presses on the monitors itself and passes them on.
- **No more flashing header buttons,** and only the button you're aiming at lights up.
- **The header has a keyboard button** that opens Type on PC.
- **The FrameWork button on a monitor** brings the Panel and Command Bar to that monitor, or hides them if they're already there - one press either way. The one in SteamUI does the same the other way round, and the Command Bar follows the Panel between Steam and your monitors.
- **A collapsed Panel docked on a monitor** keeps the monitor's handles next to the rail instead of out where the Panel would be.

## Visor and eye tracking

- **Better eye tracking calibration.** With wide Visor edges, calibration targets used to land past where the eye tracker is reliable, and the fit stretched the whole view to suit them. Targets now stay within its reach, readings past it are left out, samples are only taken while your head is steady, and the simplest fit wins unless a curved one is clearly better. Older calibrations are refitted when they load, but calibrating again gives the best result.
- **The gaze ring sits at the depth of what you're looking at,** and calibration dots show in front of anything nearer than the Visor.
- **The Visor stays in front.** It steps in front of Steam's UI as soon as it comes inside the Visor's edges, and now draws over the Panel, Command Bar and Bracers too.

## The Panel

- **A size for each place.** The Panel keeps its own size for being on its own, beside Steam, beside a monitor and above one. Docking used to shrink your free Panel a little every time - that's gone, and docked text is now the same size as free.
- **Beside a window** it keeps its own size, lined up with the top, and the corner resizes it both ways.

## Everything else

- **The Bracer's Record button turns red** while recording, like the Command Bar's.
- **Every feature has its own icon,** so similar buttons are easier to tell apart.
- **PC App update checks** now run the first time you open a window that started minimized, and repeat every 6 hours while it's open.
- **Windows:** PC Keyboard to Frame, PC text boxes and the Mirror Device picker are new on Windows, and I haven't had them on Windows hardware yet - let me know if anything's off there.

# FrameWork v1.2.1 (stable): Lighter recording, steadier Monitors

A fix-up release on top of v1.2.0: the recording work from 1.2.1-beta.1, plus three fixes.

- **Recording is much lighter on the Frame, and smooth.** Frames are converted for the video encoder
  on the GPU now, and reading the headset view is kept apart from feeding the encoder, so recording
  takes about a tenth of the CPU it used to and the video no longer stutters. Memory stays flat on
  long recordings, and colours come out true (BT.709). Details under 1.2.1-beta.1 below.
- **Removing a virtual monitor no longer takes the PC stream down.** SteamVR's compositor could crash
  when a virtual monitor's display vanished from the desktop at the wrong moment, which ended the
  whole PC stream. Now a virtual monitor you remove goes away in the headset straight away, but its
  display stays on the PC's desktop, out of sight, until SteamVR closes. Anything you left on it comes
  back when SteamVR closes. Restart SteamVR once after updating to pick this up.
- **The Bracer preview's buttons stay on the Bracer.** After dragging a button in the PC App's
  Bracer VR Preview, it could stop turning with the model and end up looking like it sat on the
  inside of the far side, until you switched to the other Bracer and back. Drags now always finish.
- **Quieter update logs.** The installer no longer prints a `framey.service: inactive` line on every
  update. If Framey is actually running, the conflict check still tells you.

# FrameWork v1.2.1-beta.1 (beta) · Lighter, smoother recording

- **Recording is much lighter on the Frame.** Each frame is now converted for the video encoder on
  the GPU instead of the CPU. That conversion alone used most of a CPU core at 30 fps and more than
  one at 60 fps; now the whole encoder side takes about a tenth of that. Same resolution, bitrate and
  encoder, so the video looks the same.
- **No more stutter in recordings.** Reading the headset view and feeding the encoder now happen
  separately, so a busy moment in the encoder no longer makes the video skip or repeat frames.
- **Recording leaves memory for streaming.** Long recordings kept growing in memory and filled the
  page cache with the video file, which left the Frame short of the memory its video decoder needs
  while streaming from the PC. Everything a recording holds now has a fixed size, and the file leaves
  memory as soon as it's on disk.
- **Truer colours.** Recordings are now converted and tagged as BT.709, the standard players expect
  for HD video, so colours no longer come out slightly shifted.

# FrameWork v1.2.0 (stable): Windows and Linux, a Setup Guide, and your whole setup from the PC

The fourth stable release, and the first one I'm sharing publicly. It carries everything from the 1.1.3 betas and 1.1.4 release candidates below - here's what changed since v1.1.2.

**Getting set up**

- **The PC App on Windows and Linux.** The same app on both, Monitors included. Windows gets `FrameWork-PC-Setup.exe` (installs for your account, with an optional firewall rule and virtual monitor driver), and Linux gets the AppImage. Pairing, installing and reinstalling FrameWork on the Frame all work from Windows.
- **Setup Guide.** The first time you open the PC App, it walks you through the Panel, Command Bar, Bracers, Visor and Monitors - set each one up, start with my own layout (**Zoli Defaults**), or skip it. Your current settings are backed up before a preset is applied.
- **SteamOS's debugger forwards.** If a SteamOS update turns Steam's network debugger forwarding back on, the PC App asks for your Frame password and turns it off for you before installing.

**The PC App**

- **Modules tab.** Every module's page from the headset - Apps, Cooling, Diagnostics, Devices, Controls, Customization and Capture - with its own on/off switch. Set things up with the Frame away; changes go through when it's back.
- **Dashboard quick controls.** Widgets do the everyday stuff right there: switch themes, flip Controls and Capture on or off, start a recording, pick a fan profile, move files. Cards resize from their lower corners in 8-pixel steps.
- **Smoother.** Pages no longer rebuild under the pointer while you record or wear the headset, and switches stay where you put them while the Frame catches up.

**In the headset**

- **Monitors is one switch.** Turning it on also sets Monitors to start with SteamVR, and the PC App keeps the two in step. Without a paired PC App, the switch is greyed out and says why.
- **Monitors come with you.** Drag a monitor onto a Bracer or dock it on the Visor. Each one has opacity, a viewing angle, portrait orientation for virtual monitors, its own lock position, and goes down to 15 cm wide. Secondary monitors run at up to 120 fps.
- **Keyboard.** Steam places its keyboard and FrameWork sizes it - a resize grip on its corner, or **Size** from 50% to 200%. Everything keyboard lives under **Customization → Keyboard**. FrameWork Keyboard's editing keys work properly in Steam's text boxes, and its background fits snugly around the keys.
- **Capture.** Recording and screenshots have their own switches and tabs. **Block Passthrough while Recording** really blocks it - nothing can turn the room on mid-recording, and any frame that shows it is blacked out. A Visor card shows the recording time, and **Stop** stops straight away.
- **Bracers.** Modules open in the same spot whichever button you press, **Copy Primary to Secondary** mirrors one arm's fit onto the other, and the left Bracer is primary on a fresh install.
- **Command Bar.** Arrange its cards and buttons. Wi-Fi, airplane mode and Bluetooth work again after December's Steam update.
- **Cooling.** The Cooling controller installs with FrameWork when you give the installer your Frame password, and the pencil edits fan profiles.
- **PC tabs on Stable and Beta SteamVR.** The PC's tabs consolidate into the Apps panel either way, including Stable's one-tab-per-monitor **PC Desktop 1**, **PC Desktop 2**.

**Updating**

Any build from v1.1.2 on offers 1.2.0 under **Updates** - in the PC App or **Settings → Updates** in the headset. If you set up a GitHub token to test the private builds, you can delete it now. Recordings made with v1.1.2 need a quick repair to open - see Capture in the User Guide.

# FrameWork v1.1.4-RC.5 (release candidate)

- **Monitors starts with SteamVR by itself.** Turning on **Monitors** is all it takes: the PC App keeps Monitors' start with SteamVR in step with the switch, so the separate **Start Monitors with SteamVR** switch is gone. A setup where the two had come apart (Monitors on but not starting, as after turning it on in an earlier RC) is put right the next time SteamVR is closed. While the change waits for SteamVR to close, **Start with SteamVR · Waiting** says so.
- **Monitors needs the PC App.** Without a paired FrameWork PC App, the **Monitors** switch in the headset (and its tile under **Settings → Panel → Modules**) is greyed out and says the PC App is required.
- **PC tabs on Stable SteamVR.** Streaming from a PC on Stable SteamVR, Steam's bar shows **Steam** and one **Desktop** tab per monitor (**Desktop 1**, **Desktop 2**). FrameWork now recognises them as the PC's, so they consolidate into the Apps panel (**PC Library**, **PC Desktop 1**, **PC Desktop 2**) and **Hide Over PC Tabs** works there too, as it does on Beta. **PC Desktop 1** keeps the key of **PC Desktop**, so a tile placed on Beta carries over.
- **Windows line endings.** The Windows PC App's bundled Frame installer is built with Linux line endings throughout (RC.4 fixed the shell scripts only).

# FrameWork v1.1.4-RC.4 (release candidate)

- **Windows install and reinstall.** The PC installer bundles Linux shell scripts with LF line endings. The PC App also repairs CRLF line endings when it unpacks an older bundle on the Frame, fixing the Bash `pipefail` error.
- **Frame readiness.** The PC App prompts for your Frame user password when SteamOS’s network debugger forwarding services are active. It closes those forwards and checks for exposed listeners again before it proceeds.
- **Bundled installation.** The install log identifies the Frame build that came with your PC App when it uses that bundle. To upgrade an older Frame from Windows, install the RC.4 PC App first, then use **Updates → Versions → Reinstall**.

# FrameWork v1.1.4-RC.3 (release candidate)

- **Setup Guide.** The PC App walks through the Panel, Command Bar, Bracers, Visor and Monitors on first launch. Customize each system, skip the guide, or reopen it from **Settings → PC App → Frame Connection**.
- **Start with Zoli Defaults.** Apply my portable Frame setup and CachyOS Dashboard layout, including which cards are shown or collapsed and where they sit. FrameWork backs up the existing settings before applying the preset on each device.
- **Primary Bracer.** The left Bracer is primary on fresh installs. If the right Bracer is the only one enabled, it takes over as primary.
- **Monitors on Windows.** The Monitors page can tell that SteamVR is running while it waits for the capture helper. Turning Monitors on sets the helper to start with SteamVR. If SteamVR is open, quit it normally and wait for the startup change to apply before restarting it.

Update both the PC App and the Frame to use Zoli Defaults. If you're on **1.1.3-beta.19** or an earlier build, install RC.3 directly from GitHub Releases. After updating, select the **Beta** update channel to get future release candidates in the app.

# FrameWork v1.1.4-RC.2 (release candidate)

- **Windows pairing.** FrameWork now uses the Windows SSH client to read the Frame’s identity before either pairing method. It avoids a Windows `ssh-keyscan` failure that RC.1 reported as SSH being off on the Frame. The app still asks you to confirm the identity before saving it.
- **Windows installation guide.** The README and User Guide explain checksum verification, unblocking a downloaded installer, and what to do when Windows Smart App Control blocks an unsigned installer.

# FrameWork v1.1.4-RC.1 (release candidate)

This release candidate brings the changes from Dev to main, including the following changes since v1.1.2.

- **PC App.** Set up Frame modules from the Modules tab, including while the Frame is away. Dashboard cards resize in 8-pixel steps and keep enough space for their contents. Devices and Diagnostics are easier to scan, and the connection and readiness dots follow the theme.
- **Keyboard and themes.** Keyboard selection, layout, size, pinning and appearance are together under **Customization → Keyboard**. The resize grip leaves the bottom-right keys accessible and keeps the saved scale when a drag begins. Themes apply immediately when selected.
- **Capture.** Recording and screenshots have independent switches and tabs. Recordings can keep passthrough out and copy to the PC, and the Visor can show recording status.
- **Monitors and performance.** Secondary monitors support their own frame-rate limits. Virtual monitors negotiate a supported rate. The PC App skips redundant page redraws during live updates.
- **Settings and files.** Bracer fit can mirror from the primary arm. Startup media lists refresh on entry, and file browsers use rounded corners and show paths inside your home folder with `~/` on Linux and Windows.
- **Updates.** The Beta channel includes release candidates. If you're on an earlier build, install this candidate from GitHub Releases so your updater can read future RC tags.

# FrameWork v1.1.3-beta.19 (beta) · Dashboard sizing and module polish

- Dashboard cards now resize vertically in 8-pixel steps and keep enough space for their contents. Diagnostics uses shorter labels, and Devices gives each entry its own bordered row and names controllers by hand. Existing layouts keep their sizes.
- Apps has a Quick Access heading in the PC App. Cooling shows when Steam defaults are active, and the Bluetooth switch sits on the right of its own card.
- Themes apply as soon as you pick them. Use the plus or pencil to add or edit one. Customization → Keyboard brings the FrameWork keyboard switch, layout, size, pin setting and appearance together.
- The keyboard resize grip leaves the corner keys clickable and keeps the keyboard at its current scale when a resize begins.
- The PC App skips redundant refreshes that caused mouse stutter. The Dashboard's connection dots and the Capture readiness dot in Settings → General follow your theme.
- Files uses rounded corners and displays paths under the PC user's home folder with `~/` on Linux and Windows. Controls, Startup, Systems and Settings use the updated labels and button placement.

# FrameWork v1.1.3-beta.18 (beta, superseded) · Dashboard and Modules

Beta.19 includes these changes and updates the remaining Keyboard references in the PC App and User Guide.

# FrameWork v1.1.3-beta.17 (beta) · Steam's keyboard handle, with a resize grip

beta.16 wasn't published (GitHub's build storage was full), so its changes below come with this one.

- **Steam places the keyboard again, and its own handle moves it.** FrameWork's keyboard placing,
  its bar, Move mode and stand-in are gone, along with keyboards on a Bracer's arm. Steam takes
  its keyboard back whenever you click something else or type in its own text boxes, and SteamVR
  hides the controllers while its keyboard is open, so FrameWork's placing kept losing to Steam's.
- **Resize grip.** The keyboard has a grip at its lower-right corner, drawn like the Panel's.
  Point at it and push the thumbstick up or down, or hold it and move the laser, to grow or shrink
  the keyboard. It follows the keyboard wherever Steam's handle puts it.
- **The Bracer's Keyboard button closes the keyboard** when it's open, instead of flashing it off
  and on again.
- **Keyboard Size.** **Controls → Keyboard → Size** sets the keyboard from 50% to 200% of Steam's
  own size, in the headset or from the PC App (with the Frame away too). The grip and the slider
  set the same thing.
- **Virtual monitors connect again.** beta.16 asked a new virtual monitor for exactly its frame
  rate (120), and KDE's virtual displays only go to 60, so the desktop refused the stream. It now
  asks for "up to" its frame rate. Restart SteamVR normally to load the fix.

# FrameWork v1.1.3-beta.16 (beta, not published) · Keyboard in Controls, faster monitors

- **Keyboard settings moved to Controls.** **Controls → Keyboard** (in the headset, and Modules →
  Controls in the PC App) replaces Systems → Keyboard. **Use FrameWork Keyboard** is at the top;
  off, the rest hides and Steam places its own keyboard. Left always comes before Right.
- **A Bracer's Keyboard button can open in the room.** Each Bracer has **Opens: On the Bracer / In
  the Room**. Moving that keyboard onto an arm or into the room changes it too.
- **A drawing of the keyboard's place.** Facing the Bracer and from the side, updating as you
  slide. Angles go in 1° steps.
- **Smooth placing on a Bracer.** The 15° snapping and the landing outline are gone: the keyboard
  goes on the arm exactly as you hold it.
- **Steam's text boxes keep a Bracer keyboard on the Bracer.** When Steam takes a Bracer keyboard
  over for its own text box, FrameWork asks SteamVR to keep it at that Bracer instead of moving the
  overlay itself (which broke typing). It stays where the arm was when it opened, since SteamVR
  hides the arm while its keyboard is open. Experimental: tell me if it still jumps.
- **Touching the Bracer with a keyboard open isn't possible.** SteamVR hides controllers from every
  other app while one of its keyboards shows. The laser works.
- **Secondary monitors are no longer held at 15 fps.** An unmeasured link held them there. They now
  run at the **Secondary Limit**, which goes up to 90 and 120, and the capture budget is twice as
  big.
- **Steadier, higher monitor frame rates.** Each monitor uploads on its own instead of waiting its
  turn behind the others, frames are paced to a schedule instead of being dropped when they arrive
  a little early, and copying a frame takes one pass. Restart SteamVR normally to load the new
  Monitors helper.
- **The Visor map's monitors stay inside the map.** Visor-docked monitors are clipped to the map,
  and their names stay on it.

# FrameWork v1.1.3-beta.15 (beta) · Keyboard as a System, tidier monitors

- **Typing into Steam works again.** When Steam takes a keyboard over for its own text box, it
  moves it to its own spot; FrameWork now leaves it there for that time, because moving it back
  (as beta.14 did) lost Steam's text cursor.
- **The Panel, Bracers and monitors take clicks while a keyboard is open.** The laser stayed off
  for FrameWork while Steam's keyboard showed.
- **Snapping onto a Bracer.** Moving a keyboard, the stand-in shrinks to that arm's keyboard size
  around the spot you hold, and a lit outline shows exactly where it lands, with its tilt, turn and
  roll in 15° steps relative to the arm. The reach is tighter (18 cm from the forearm, measured
  from where you hold it), so it no longer lands on the far side of the arm.
- **Keyboard is a System.** **Systems → Keyboard** has **Fit** (Move, and each Bracer's keyboard
  place with 15° angle steps) and **Behavior** (Use FrameWork Keyboard, Layout, Layout on a Bracer,
  Keep Keyboard Open). These work with the Customization module off; the keyboard's look stays in
  Customization → Keyboard.
- **Monitor lock position.** Each monitor's options have **Lock Position**: the button row, or
  just inside any corner. Linked monitors share one.
- **A locked monitor shows only its lock.** The opacity, eye, FrameWork and other header buttons
  hide until you unlock it.
- **Smaller monitor buttons, smaller monitors.** The buttons below a monitor are 30% smaller, and
  monitors go down to 15 cm wide (from 30 cm).

# FrameWork v1.1.3-beta.14 (beta) · The keyboard stays where you put it

- **Attach anywhere along the forearm.** A keyboard let go within about 25 cm of a Bracer's
  forearm (not just near the hand) goes on that arm, and once it's attached it stays attached while
  you fine-tune it unless you pull it 40 cm away.
- **Exactly where you let go.** A keyboard on a Bracer can now sit at any angle and further from
  the cuff, so it no longer gets nudged to the nearest allowed spot. Fit → Keyboard's sliders go
  as far.
- **Typing in Steam's text boxes keeps it mounted.** Steam takes the keyboard over for its own text
  boxes; FrameWork now keeps it where it was instead of moving it to Steam's place in the room.
- **Steam is only left to place its keyboard in a real tug-of-war** (frame by frame), not when it
  takes it back once per click or key.

# FrameWork v1.1.3-beta.13 (beta) · Moving the keyboard, reworked

- **Move mode.** The handle under a keyboard (or **Move Keyboard** / **Move Steam's Keyboard** in
  Fit → Keyboard) closes it and shows a stand-in: drag it with the laser - it follows your hand and
  turns with it - and let go. Near a Bracer it goes on that arm, where you let go; anywhere else,
  in the room. Drag again to fine-tune, then **Done**.
- **Each keyboard goes anywhere.** The left Bracer's, the right Bracer's and Steam's keyboard each
  have their own place - either Bracer or the room - including Steam's keyboard on an arm.
- **No more fighting Steam.** If Steam keeps pulling its keyboard back to its own spot, FrameWork
  lets it for that time instead of fighting, which is what left the keyboard drawn in one place with
  its handle in another.
- **A Bracer's keyboard opens on its arm whenever that Bracer is on** and its controller is known;
  before, the Bracer also had to be placed on the hand at that moment, or the keyboard went into the
  room.

# FrameWork v1.1.3-beta.12 (beta) · A keyboard place for each opener

- **Each opener has its own place.** The left Bracer's Keyboard button opens the keyboard on your
  left arm, the right one's on your right arm, and anything else (Steam's menus, games, the Panel)
  in the room in front of you. Docking and Undock are gone.
- **Move and turn it in VR.** Click the handle under the keyboard, and its outline follows your laser
  and turns with your hand; click to put it down. That place is kept: on the arm, relative to the
  arm; in the room, relative to the way you face when it opens. Fit → Keyboard still has sliders
  for a Bracer's place.
- **A slim bar.** The bar under the keyboard is now just a handle (plus the pin on FrameWork's own
  keyboard), sized to the keyboard, and shows under Steam's keyboard too.
- **No floating stand-in.** The keyboard outline an unlocked Bracer showed is gone; the handle does
  the job.

# FrameWork v1.1.3-beta.11 (beta) · A simpler keyboard bar

- **Dock in one press.** The keyboard's bar now has **Dock**: the keyboard goes straight onto your
  other arm's dock point. **Undock** puts it back in front of you.
- **Move it by clicking.** Click the handle, and the keyboard's outline follows your laser; click
  the outline to put it down (over a dock point, it docks). It no longer drops by itself after a
  few seconds - after 30 seconds untouched it goes back where it was.
- **The pin no longer fights you.** The keyboard's own hide key closes it even when pinned. The pin
  only keeps it open when you click FrameWork's own things (the Bracer, the Panel, the bar).
- **The keyboard stays where you put it.** Reopened, it comes back in the same place instead of
  jumping in front of you, and Steam moving it back is undone.

# FrameWork v1.1.3-beta.10 (beta) · Dock points, a steadier Bracer, and monitor fixes

- **The Bracer stays out while the keyboard is open.** Opening the keyboard from the Bracer used to
  let the Bracer retract after a while, and retracting closed the keyboard. Now neither happens.
- **The keyboard's bar shows.** FrameWork's keyboard opens in front of you, low and tilted up, so
  its bar (pin, handle, Undock) appears under it and you can drag it.
- **Dock points for the keyboard.** While you carry the keyboard, a dashed outline on your other
  arm shows where it docks. **Fit → Keyboard** sets that spot (size, place, tilt) whether or not
  it's docked, and the outline shows on the Bracer while it's unlocked.
- **Layout on a Bracer.** **Customization → Keyboard → Layout on a Bracer** gives FrameWork's
  keyboard its own layout while it's docked, or **Same** for your usual one.
- **The Bracer's handle stays put.** The four-arrow handle no longer turns to face you as you move
  - it's fixed to its rail, so it looks the same from every side.
- **Dock points for monitors.** Hold a monitor and dashed outlines show where it can dock on your
  arms: standing where the module panel opens, or lying along the outside or inside of the
  forearm. Bring it near one or point at it - it lights up and buzzes - and let go.
- **Docked monitors hold still while you move them.** Turning the arm a monitor is docked on no
  longer swings it while you're holding it; it rides the arm again from where you let go.
- **Undock goes back.** Undocking puts a monitor back where it stood in the room, at its old
  size; docking it again puts it back at its last place and size on that Visor or arm.
- **Opacity in VR.** A new button at the left of a monitor's header steps its opacity through
  100, 80, 60 and 40%.
- **No more black backs.** Monitors hide when you're behind them, and a new **Viewing Angle**
  hides one when you're too far off to the side.
- **Portrait virtual monitors.** A virtual monitor's **Orientation** can be Landscape or Portrait.
  On Windows, portrait sizes come with this version's virtual display driver.
- **Visor monitors on the Visor map.** The PC App's Visor map shows monitors docked on the Visor;
  drag one to place it in your view.
- Restart SteamVR on the PC once to load the monitor changes.

# FrameWork v1.1.3-beta.9 (beta) · Drag the keyboard and monitors onto a Bracer

- **Dock the keyboard by dragging it.** FrameWork's keyboard has a small bar under it: a pin, a
  handle and Undock. Grab the handle and carry the keyboard's outline onto a Bracer (or touch that
  wrist with the carrying hand) to dock it; let go anywhere else and it stays there. The keyboard
  closes while you carry it and opens again where you put it - SteamVR hides the controllers
  while its keyboard is open, so the outline stands in for it. **Carry the Keyboard** is gone.
- **Keep the keyboard open from the keyboard.** The bar's pin keeps it open. It's the same as
  **Keep Keyboard Open** in the Bracer's Fit settings.
- **Undock** on the keyboard's bar, or in **Fit → Keyboard**, puts it back in the room.
- **Dock a monitor on a Bracer by hand.** Hold a monitor by its header, bring that hand to your
  other wrist (it buzzes when it's close enough) and let go. **Undock**, beside the lock, leaves
  it in the room. The Monitors page's **Carry** is now **Dock**.
- **Docked monitors' controls fit them.** They shrink with the monitor, and on a Bracer they sit
  above it instead of over your hand. Restart SteamVR on the PC once to load this.

# FrameWork v1.1.3-beta.8 (beta) · Carry the keyboard and monitors, one spot for modules

- **Modules open in one place on the Bracer.** Each arm button used to open its module beside
  that button, so the panel jumped around depending on which one you pressed. Every module now
  opens in the same spot - wherever you've put the module panel.
- **The keyboard can ride on your arm.** **Fit → Keyboard → Carry the Keyboard** puts SteamVR's
  keyboard on that Bracer whenever it opens. Place it with the sliders, or unlock the Bracer and
  grab the keyboard's outline (SteamVR hides your controllers while its keyboard is open, so the
  outline stands in for it). Both arms have their own.
- **Keep Keyboard Open** stops the Bracer's Keyboard button's keyboard from closing when you click
  away. Press the button again to put it away.
- **Monitors can come with you.** A monitor's new **Carry** setting puts it on the **Visor** (it
  follows your head) or the **Left** or **Right Bracer** (it follows that arm). Grab it in VR to
  move it, or step it **Across**, **Up**, **Distance**, **Turn**, **Tilt** and **Roll** from the
  Monitors page in the headset or the PC App. **Lock placement** holds it there. Restart SteamVR
  on the PC once to load it.
- **Monitor opacity.** Each monitor has an **Opacity** slider, from 10% to fully solid.

# FrameWork v1.1.3-beta.7 (beta) · Wi-Fi, airplane mode and Bluetooth work again

- **Wi-Fi, Airplane Mode and Bluetooth work again** on the Command Bar, after the latest Steam
  update broke them. Steam rebuilt its interface in a way that hid the settings FrameWork reads
  and changes. FrameWork now finds them a different way, once each time Steam starts. The same
  fix brings back Devices' Bluetooth list and pairing, Steam's notifications, owned startup
  movies, and choosing a launched app's tab from the Command Bar.
- **Hide while Recording is gone.** Hiding the Panel, Bracers or Visor while recording also took
  them away from you, so you couldn't use them mid-recording, and it didn't work reliably. They
  now stay up while you record. **Block Passthrough while Recording** still keeps your room out.

# FrameWork v1.1.3-beta.6 (beta) · No more pointer stutter, polish before release

- **The pointer doesn't stutter any more.** While you recorded, copied a recording to the PC or
  wore the headset, the open page was rebuilt every second or so - in the headset's Panel and in
  the PC App alike - because the recording's seconds, the copy's progress, where your eyes were
  and whether a controller was tracked all counted as changes. Whatever the pointer was over got
  swapped out under it. Pages now stay as drawn: the recording clock, the copy percentage and
  the Visor's Look line update in place, and the Bracer view alone redraws for tracking.
- **The VR Preview shows the whole rail.** Its bottom was cut off under the Settings button when
  the tab rows changed height; the preview now always fits its frame.
- **Locks fit their buttons.** The lock beside Modules (and Command Bar Items) is drawn to the
  edges of its button, not past them onto the list below.
- **The primary monitor's star fills in**, so choosing it shows on the star itself.
- **Monitors has no Docking section.** You dock the Panel and Command Bar to a monitor in the
  headset, by dragging them onto it.

# FrameWork v1.1.3-beta.5 (beta) · Bracer preview keeps Top on top, plainer Hide while Recording

- **The PC's Bracer preview marks the rail you're actually looking at.** Turn the model over and the
  outline used to stay on the rail it was first aimed at, now on the far side, drawn right where
  the near rail is - so Top looked like it had jumped to the bottom and back. The outline, the
  highlighted name and **Facing:** now follow whichever rail faces you, the far side's edges are
  dashed, and **‹ ›** step on from the rail you're facing.
- **Hide while Recording has no icons.** Panel & Command Bar, Bracers and Visor were borrowing the
  icons of other buttons, so they're plain switches now.

# FrameWork v1.1.3-beta.4 (beta) · Dashboard cards rebuilt, Cooling installs with FrameWork

- **Dashboard cards have their module's icon** beside the title, and every card's switches sit at
  the top, right under it, with the label on the left and no On/Off text.
- **Files on the Dashboard is the Utilities file browser** - both sides, the transfer arrows and
  everything else, in a full-width card. Switch to Utilities and it's there as usual.
- **Cooling's card** shows the temperature beside the fan meter and percentage, then the
  **Cooling Profile** and **Performance Profile** pickers.
- **Devices lists your devices** (headset, controllers and paired Bluetooth devices) with whether
  they're connected and their battery, under its Bluetooth switch.
- **Clipboard text wraps** inside its card, and **Customization** puts **Use FrameWork Keyboard**
  last, after the theme switches. The **Apps** widget is gone.
- **Switches don't bounce any more.** Flipping a switch (most noticeably in Capture) could show it
  on, then off, then on again while the Frame caught up. A switch now stays where you put it until
  the Frame confirms, and only moves back if the change is refused. Capture's replies also carry
  the new settings straight away.
- **Cooling installs with FrameWork.** Give the installer your Frame password (an optional field in
  the PC App, or a prompt in Konsole) and the Cooling controller is installed with it - no separate
  script. The password is used once and never stored. Updates that change the controller keep the
  one you have running, and Cooling tells you to install again with the password to refresh it.
  Uninstalling FrameWork puts Valve's fan control (and stock clock limits) back first.
- **Knocks say why they can't hear you.** If the Controls helper gets no controller poses, it now
  falls back to SteamVR's standing poses, and Controls → Knocks says what's missing (no controllers,
  no right or left hand, no poses) instead of staying silent.

# FrameWork v1.1.3-beta.3 (beta) · Dashboard quick controls, Cooling profile editing

- **The Dashboard is for doing things now, not just looking.** Widgets carry their module's
  everyday controls: **Apps** has a button for each Panel app and a menu for each folder, **Capture**
  has Record/Stop with the time so far and its switches, **Customization** has a theme picker and the
  FrameWork Keyboard, System-Wide and Match Tint switches, **Controls** switches the aux button,
  knocks and taps, and **Cooling** has fan and performance profile pickers. **Capture** is a new
  widget.
- **Files is a small transfer.** The Files widget lists the newest files in the Frame's Transfer
  folder: **Get from Frame** (or a double-click) brings them over, and **Send to Frame…** or dropping
  files on the list sends them. It uses the same checked, resumable transfers as Utilities, and they
  show in Utilities' queue too.
- **Cooling shows what's running.** The banner names the profile the fan controller is running
  ("Quiet cooling is active", or your own profile's name), and the fan curve sits right under it.
- **Edit a profile with the pencil.** A pencil beside the profile list edits the picked profile's
  curve and name. The name box only shows while you're editing. Editing a built-in curve makes a
  copy of it. **+ New Profile** in the list starts a new one.
- **75% fan is back.** The fan has 69 steps for 31-100%, so one percent is always skipped. Readings
  now round up, so the gap is at 51% instead of 75%. The Dashboard, Diagnostics and Cooling all show
  the same number.
- **Screenshots' Save Folder is last.** On Capture's Screenshots tab, **Save Folder** is now at the
  bottom in its own group, the same as on the Recording tab.

# FrameWork v1.1.3-beta.2 (beta) · Modules in the PC App, Capture tabs, no room in recordings

- **Block Passthrough means blocked.** With **Block Passthrough while Recording** on, passthrough
  can't come on at all until you stop: the passthrough button, knocks, taps, the Command Bar and
  SteamVR's own Room View button are all refused, so nothing flips it on and then off again. The
  recording also holds its newest frames for a moment, so if the room ever shows, those frames are
  blacked out before they're written. With the switch off, passthrough works normally while you
  record.
- **FrameWork Keyboard types the right thing.** Delete, End, Home, Num Lock and the other editing
  keys used to type junk like `[3~` (and Delete closed the keyboard). Games and apps only take
  characters and arrows from a headset keyboard, so the keys that can't be sent there do nothing.
  In Steam's own text boxes (the library search, chat, the browser) Delete, Home, End, Page Up and
  Down, Shift and Ctrl selection, and Ctrl+A, Z, Y, C and X really edit. Num Lock now switches the
  numpad between numbers and arrows.
- **No more big black box behind the keyboard.** The background is now a panel that fits snugly
  around the keys. **Background Opacity** at 0% makes it fully clear.
- **Capture has Recording and Screenshots tabs.** Capture's one switch is now two:
  **Recording Capture** and **Screenshot Capture**, each with its own tab. With only one on, its tab
  is open straight away. Turning Recording off also stops a recording that's running.
- **Hide while Recording.** "Leave Out" is now **Hide while Recording**, and each switch says
  "Enable to hide this feature while recording."
- **Recordings folder on the PC.** The PC App now makes the **Recordings** folder in FrameWork's
  folder (beside Screenshots) and lists it under **Settings → PC App → Folders**.
- **Look zones are even.** A module's look zone now reaches out the same on every side. Dragging any
  side on the Visor map sets all four, and zones saved lopsided (the clock's was) are evened out to
  their widest side.
- **Modules tab in the PC App.** The PC App's Tweaks tab is now **Modules**: Apps, Cooling,
  Diagnostics, Devices, Controls, Customization and Capture, each the same page as in the headset
  and each with its own on/off switch at the top. Set up folders, fan profiles, Controls,
  Customization and Capture with the Frame away or not streaming; the changes are kept on the PC
  and sent when it's back. Diagnostics and Devices need the Frame there, since they're live.
- **Tweaks is gone; its settings moved.** **Send tracking over OSC**, **SteamVR Compatibility** and
  **Desktop Capture** are in **Settings → General**. VRChat's OSC address is in **Controls →
  Preferences**, next to the mute action that uses it. A Bracer button that opened Tweaks now opens
  Settings, and Settings gets the attention mark when the PC Desktop capture is stuck.
- **Fix:** Capture's Screenshots settings sometimes stayed on "Reading screenshot settings…" until
  Controls had been opened.

# FrameWork v1.1.3-beta.1 (beta) · Recording card, quick Stop, arrange the Bar

- **Recording card on the Visor.** While you record, a card shows a red dot and how long it's been
  going (top-left by default). Move it, hide it or change its opacity in **Systems → Visor** like any
  other card.
- **Stop stops straight away.** Stop used to take about 15 seconds to land, because the sound never
  ended by itself. Now the buttons show stopped at once, the file is finished in a second or two,
  and the sound and picture come out the same length.
- **Recordings play again.** Recordings made with v1.1.2 wouldn't open ("Invalid data"): the file's
  header was written before the Frame's encoder had described the video. New recordings are fine,
  and still playable if they're cut off part way. To fix older ones, run
  `python3 tools/repair_recording.py FILE.mp4` on the Frame; it writes `FILE_repaired.mp4` beside it
  and leaves the original alone.
- **Block Passthrough can't leak the room.** If SteamVR won't turn Room View off (it ignored the
  request with Steam's library open), the recording gets black frames instead of your room until
  passthrough is really gone. It checks a few times a second and starts black until it's sure.
- **FrameWork Keyboard: every key works.** F1–F12, Print Screen, Delete, Home, End, Page Up and
  Down, the numpad, Alt and Super were greyed out in text boxes. They all send now. The grab handle
  sits below the keys again, clear of Space, Fn and Hide.
- **Command Bar Items: Cards and Buttons.** **Systems → Bar** lists **Cards** (Clock and Battery,
  which sit on top of the bar) and **Buttons** (in the order they sit on the bar), each with its
  icon. The lock beside **Command Bar Items** lets you drag them into a new order. The bell now sits
  with the other buttons.
- **Reorder Panel modules.** **Systems → Panel → Buttons** has a lock beside **Modules** to drag
  them into order. **Icons and Order** is now just **Icons**.
- **Capture is in Systems.** In the PC App, Capture moves from its own tab into **Systems**, the same
  as in the headset.
- **Desktop Capture lives in Capture.** The PC Desktop capture settings move from Tweaks to Capture
  (they stay in Tweaks if Capture is off).
- **Files opens at your FrameWork folder:** `~/Documents/FrameWork` on the Frame and on Linux, and
  `Documents\FrameWork` on Windows, not a fixed path.

# FrameWork v1.1.2 (stable): FrameWork Keyboard, Capture and recording

The third stable release, cut from `main`. It carries everything in the v1.1.1 betas below, plus
this round. Typing on the FrameWork Keyboard and recording while the headset is worn are still to be
confirmed on hardware.

- **FrameWork Keyboard.** **Customization → Keyboard → Use FrameWork Keyboard** puts FrameWork's own
  keyboard in place of Steam's wherever the headset asks for one. Choose a **Layout**: **40%**,
  **60%**, **75%**, **TKL**, **1800** or **100%**, each with its own keys (Fn layers on the smaller
  ones, a numpad on 1800 and 100%). Your theme, key style, roundness and opacity apply, and the
  preview shows the layout you picked. Shift (tap twice to lock it), Ctrl, Alt and Super stay held
  for the next key, and held keys repeat. On the PC Desktop, keys and chords go to the PC as real
  keys.
- **The keyboard looks after itself.** If Steam updates and FrameWork can't find its keyboard, you
  get Steam's own keyboard (themed, if **Theme Steam's Keyboard** is on) and FrameWork keeps trying.
  It comes back by itself once it can. Turning it off gives you Steam's keyboard straight away.
- **Capture.** A new module, before Tweaks, for recordings and screenshots. Screenshot settings
  have moved here from Tweaks.
- **Record what you see.** **Record** in Capture, on the Command Bar or on a Bracer button starts
  recording what's in the headset, with the Frame's sound and, if you like, your microphone. It
  records on the Frame's own video encoder (HEVC or H.264, 30 or 60 fps, three quality steps) into
  the `Recordings` folder, and the button turns into **Stop** while it runs. Recording stops by itself when the Frame runs low on space.
- **Block Passthrough while Recording** (on by default) keeps your room out of recordings: Room
  View goes off when recording starts and comes back when it stops.
- **Leave Out** the Panel and Command Bar, the Bracers or the Visor. They're hidden from you too
  while recording, and the FrameWork button still brings the Panel back if you need it.
- **Copy to PC** sends each finished recording to the paired PC's `Recordings` folder in pieces,
  picking up where it left off after a dropped connection.
- **Record** can go on the Command Bar (**Systems → Bar → Buttons**), on a Bracer button, or on a
  Controls binding (**Start or stop recording**).
- **Icons on Panel buttons.** **Systems → Panel → Buttons** shows each module's icon beside its
  name, in the headset and the PC App.
- **Dock buttons light up when docked**, and the Bar's dock icon points down, the same in the
  headset and the PC App.
- **Steam's bar stays tidy.** Icons the Command Bar has taken over (like the volume icon) are hidden
  again if Steam brings them back.
- **Desktop keys arrive whole.** Keys sent to the PC Desktop as several pieces (arrows, Fn keys and
  chords) are put back together before they're sent, so they no longer come through as stray
  characters.

# FrameWork v1.1.1-beta.19 (beta) · One Monitors switch, smoother pointer

- **One Monitors switch.** **Monitors** turns the Frame's Monitors module and this PC's capture
  service on and off together; off also stops its start with SteamVR. In beta.18, switching it off
  left the capture service running (the PC refused the combined change); now nothing of Monitors
  runs while it is off. Should the two ever disagree, a **PC Capture Service** row offers **Start**
  or **Stop**.
- **Smoother hovering in the PC app.** The pages no longer rebuild every few seconds when nothing
  they show has changed (the Command Bar's status, read every 5 seconds, redrew pages that do not
  show the bar). Hover highlights and the pointer stay steady, and the app and the headset draw
  less while idle.
- **Close with the octagon ×.** The License, Third-Party Notices and What's New windows close with
  the octagon button at their top right, as the Dashboard's cards do.

# FrameWork v1.1.1-beta.18 (beta) · Systems, Top rail first, lighter when off

- **Settings → Systems in the headset.** Settings has four tabs: **General**, **Systems**,
  **Updates** and **About**. Systems holds Panel, Bar, Bracers, Visor and Monitors.
- **Bracer rails, Top first.** The layout lists Top, Top Inner, Inner, Bottom Inner, Bottom,
  Bottom Outer, Outer and Top Outer, and buttons without a place of their own fill the Top rail
  first. With the Bracer unlocked, drag a rail's name (or press Alt+Up/Down on it) to reorder the
  list; the order is kept for both arms. Buttons you have already placed stay where they are.
- **FrameWork Button** is the first row of the Bracer's Layout.
- **Copy Primary to Secondary.** Easy Setup places the secondary Bracer as the mirror image of the
  primary one; buttons stay as they are.
- **On the PC** (Mirror in the Headset, Find It) is in the PC app only.
- **Visor modules start folded** and keep each fold through closing, reopening and changing tabs.
- **Eye-tracking calibration.** Its state (Calibrated, Not calibrated, or the target count) sits
  beside **Calibration**; Calibrate's and Quick Check's notes are on separate rows. **Reset** asks
  for a second, red **Confirm Reset**.
- **Off means off.** A system switched off shows only its switch. The Visor hides its tabs and
  settings while off. Turning **Monitors** off also stops the PC Capture Service and its start
  with SteamVR, and Start Monitors with SteamVR and Default Frame Rate show only while it is on.
- **Readable licence and notices.** About's License and Third-Party Notices read as paragraphs
  and lists, without the gaps of their wrapped text, and the notices no longer show
  "([LICENSE](LICENSE))".

# FrameWork v1.1.1-beta.17 (beta) · Less clutter, right-click menus

- **Both Bracers in every Settings → Bracers.** The **Left Bracer** and **Right Bracer** tiles, each
  with its switch, now also show in the Panel's VR Preview on the PC, as they do in the headset
  and in Systems → Bracers.
- **Dragging a Bracer button just moves it.** In Bracers → Buttons, dropping a button on a slot
  places it there without opening its options.
- **Right-click menus in the PC app.**
  - **Bracer layout:** Options or Remove on a button, and Add a Button Here on an empty slot.
    In the Bracer's VR Preview, right-click a button to remove it.
  - **Files lists:** Open, Send to Frame or Send to PC, Copy Path, Delete, New Folder and Refresh.
  - **Dashboard cards:** Refresh, Collapse and Remove from Dashboard.
  - **Tabs:** lock or unlock them.
  - The browser's own menu (Back, Reload...) no longer appears in the PC app's pages.
- **The VR Preview folds with a handle.** A slim handle half-way down the preview's left edge
  slides it away to the right; folded, the handle waits at the same height against the window's
  right edge. It replaces the **<** in the preview's header and the **>** beside the Systems tabs.
- **The tabs' padlock is at the right end** of the tabs band.
- **Compact About and Updates.** Each row's name, text and buttons sit together again, with the
  spare space below the cards. Updates' first row is **Status** ("Not checked yet", "Fully up to
  date", or the update on offer) beside **Check for Updates**, on the PC and in the headset.
- **Home in Files.** A house button beside the up arrow opens each side's FrameWork folder.
- **Exit FrameWork.** The headset's About names its button **Exit FrameWork**.
- **Less helper text.** The how-to paragraphs (padlock and drag instructions, docking notes,
  where-things-are notes) are gone; the Bracer preview's instructions are its tooltip.

# FrameWork v1.1.1-beta.16 (beta) · Tabs that stay put

This is beta.15, whose release did not finish publishing (GitHub's build machines could not reach
Ubuntu's package servers).

- **The tabs have their own band.** The PC app's tabs now sit on a band across the top of the
  window, above the page and the VR Preview, with the open tab's sub-tabs (Systems' parts and
  Settings' **General** and **PC App**) on a second row. They no longer shift or change size when
  you switch tabs or when the VR Preview opens or folds away. The buttons for the open tab
  (**Add Widget**, Refresh, and Systems' **>**) keep fixed places at the band's right.
- **Lock for the tabs.** The tabs can only be dragged into a new order while the padlock at the
  band's left is open, so a click between tabs no longer moves one by accident. The app starts
  with it locked.
- **Versions belong to Updates.** The Updates tab lists what the Frame and this PC run, under the
  update check, with **Exit on Frame**. About now has only the license, the notices and the
  source. The separate Installation card is gone: the Frame's row offers **Install FrameWork**,
  or **Reinstall** once FrameWork has been seen on that Frame.
- **Reinstall, with a clean option.** Reinstall first reads what the Frame has (version, service,
  native panel, free space; it stops if less than 512 MB is free), runs the readiness check,
  then installs again. Your settings, layouts and themes are kept. **Clean install** builds every
  native helper afresh and, once the new install runs, removes the older versions kept on the
  Frame. If the Frame cannot rebuild the native panel, the install stops and the Frame keeps what
  it had.
- **Octagon buttons on the Dashboard.** The cards' close (×), Refresh and Open Terminal buttons
  are now the same octagon buttons as the Panel's own **+** and **×**, at the same size. Open
  Terminal is a **>_** terminal button beside Refresh in the Connections card's header.

# FrameWork v1.1.1-beta.14 (beta) · A simpler Monitors list, and Bracer buttons added in place

- **Add Bracer buttons where they go.** In Bracers → Buttons, select an empty slot to choose
  what goes there: a module, a **Quick Action** or one of **Your Own** commands. Hover over a
  choice to see what it does. Select a button to open its settings under its rail: its rotation,
  and a trash can to remove it. Then select an empty slot to move the button there. The **Add
  Buttons** list, and the "Selected:" line with its help text, are gone.
- **Bracer buttons that do things.** Besides modules, a button can now run any Controls
  action, such as passthrough, mic mute, media keys, a screenshot, recenter, Steam's dashboard
  or the Visor's switches. It can also run a command of your own: **New Command** takes a name
  and the command to run (an app, say), and saves it with Controls' commands. These run when
  pressed, whether or not Controls is on. Up to 16 per Bracer.
- **Enable Bracers: Left and Right.** "Show This Bracer" and the Primary/Secondary and arm
  choices are replaced by two tiles, **Left Bracer** and **Right Bracer**. Each has its own
  switch, and selecting a tile chooses the Bracer you are setting up.
- **Buttons stand upright at 0°.** **All Button Rotation** was -180° for upright buttons; that is
  now 0°. Saved Bracers are moved over once, and any other angle you chose keeps its look.
- **The Controller mark lines up with the Bracer's opening** in its VR Preview. It sits on the
  Bracer's axis, with a dashed line from the opening to where the controller is held.
- **Tabs for Panel, Bar and Visor too**, as the Bracers have, so there is less to scroll:
  - **Panel:** Buttons (its modules, icon size and order), Fit (text size and docking) and
    Behavior (Steam and Apps).
  - **Bar:** Buttons (its items), Fit (sizes and docking) and Behavior (Steam's own bar).
  - **Visor:** Modules, Fit (distance and edges) and Behavior (Look and the button chord).
- **A clearer Visor map.** The numbered grid is gone. The middle of your view is marked with
  dashed lines and a ring, and the faint grid is every 10°. Each edge has one tag giving its
  angle from the middle (↑ 25°, ↓ 15°, ← 45°, 45° →), and a key under the map explains them.
- **Files go anywhere.** Utilities → Files was kept inside each side's Transfer folder. Now
  both sides go up to any folder with the up arrow, or open one typed into the path bar with
  **Go** or Enter. The path bar shows the folder you are in, and the extra line under it is
  gone. On the Frame, new folders and deletions are kept to your home folder.
- **Tweaks:** the screenshot setting "Also in Steam" is now **Save to Steam**.
- **Open Terminal.** The Dashboard's Connections card has an **Open Terminal** button. It opens
  your PC's own terminal app (Konsole, GNOME Terminal and others on Linux; a console window,
  or Windows Terminal, on Windows), signed in to the Frame over SSH with the PC app's key. If
  the connection fails, the window stays open so you can read why.
- **Monitors are one list.** Each monitor has one line with its resolution, its refresh rate
  for the PC's displays, and the frame rate it is sent at in VR. A star marks the primary
  monitor, and a trash can removes the monitor (select it twice to confirm). Select a line to
  set the rest under the list. This replaces the **Monitor** dropdown, and the **Priority** and
  **Remove** rows. The headset's Monitors module gets the same list.
- **Monitors with SteamVR closed.**
  - The list shows the PC's own displays and any you removed (with **Restore**).
  - It also shows virtual monitors still to be made when SteamVR starts, each with its own
    trash can. Before, after removing every monitor the page could still say "2 new virtual
    monitors are made when SteamVR starts", with no way to remove them.
  - You can make one of the PC's displays the primary monitor before FrameWork has shown it.
  - You can set a virtual monitor's resolution, or a KDE display's.
- **Fixed: Choose Monitors… did nothing with every monitor removed.** It now always works. On
  Linux the page says the sharing dialog opens when SteamVR next starts.
- **Systems' VR Preview folds away.** Select **<** at its left to slide it into the settings,
  which then fill the window. **>** at the right of the Systems tabs brings it back. The app
  remembers your choice.
- **Tabs and frames.**
  - The PC app's tabs and Systems' parts are now centred.
  - Each tab is outlined in the theme, with a line between neighbours.
  - The VR Preview has a rounded frame in the theme's accent.
  - All seven tabs fit beside the preview.
- **One lock on the Panel preview.** The padlock beside **+** in the preview's Apps is gone. The
  lock in the VR Preview's header is the one.
- **Polish.**
  - Chevrons are centred in their buttons, on the Dashboard and in Systems.
  - Settings → PC App, Updates and About fill their width, as Tweaks and Settings → General do.
- **Fixed: the Dashboard's Cooling widget offered "Custom (unsaved)"** even when no such profile
  existed. Like the Cooling module, it now shows **Custom** only while an unsaved custom curve is
  in use.

# FrameWork v1.1.1-beta.13 (beta) · Every monitor setting, anytime

- **Monitors are fully configurable from the PC app.** Choose a monitor to set its visibility,
  priority, resolution, frame rate, size, curvature, tilt, links and removal. You can also add
  virtual monitors and re-pick the PC's displays (**Choose Monitors…**, or **Restore Removed
  Monitors** on Windows). The PC app now answers these itself, so they work with the Frame away or
  connected but not streaming. Before, Monitors showed "PC companion unreachable".
- **Monitors with SteamVR closed.** Every saved monitor is listed and can be changed. Changes apply
  when SteamVR next starts: frame rates for secondary and later monitors, size and shape,
  visibility, adding or removing virtual monitors and leaving out a PC display. Resolution and
  linking need SteamVR running, because they depend on where the monitors are. Unlinking works
  anytime. The headset's Monitors module gets the same.
- **Size, curvature and tilt are always shown.** They are no longer under **Fine Adjustments**.
  **Remove Monitor** is now the last setting of each monitor.
- **One lock for everything you can rearrange.** **Panel**, **Bracers**, **Visor** and
  **Monitors** each have a lock button in the same place, at the top right of the VR Preview:
  - Panel: unlock to drag rail modules into a new order.
  - Bracers: unlock to arrange the Bracer by hand.
  - Visor: unlock to drag Visor modules on the map.
  - Monitors: unlock to drag the PC's displays in the Display Arrangement.

  In the headset, **Move Modules** (Visor) and **Edit Bracer** are now lock buttons instead of
  switches.
- **Display Arrangement fits its pane.** It no longer shows a scrollbar it doesn't need, and the
  dark corners around it are gone.

# FrameWork v1.1.1-beta.12 (beta) · Installing from the PC works again

- **Fixed: installing or updating the Frame from the PC app failed** in v1.1.1-beta.11 with
  "cannot stat … LICENSE". The Frame's installer copies the license and third-party notices for
  **Settings → About**, but the PC app's bundle for the Frame left them out. It now includes them,
  and the installer no longer fails when they are missing. Update the PC app first, then the Frame.

# FrameWork v1.1.1-beta.11 (beta) · Monitors beside their arrangement

- **Monitors beside their arrangement.** **Systems → Monitors** now looks like the other Systems
  tabs: its settings on the left, and the PC's **Display Arrangement** on the right where they show
  their VR Preview. Choosing a monitor on either side chooses it on the other.
- **About.** The Frame's **Settings → About** now matches the PC app's: the version, the license
  and third-party notices, and the source. Both read the license from the copies installed with
  FrameWork, so it opens offline (the old link to GitHub did not open while the repository is
  private). FrameWork's copyright line is added; it stays GPL-3.0-or-later.
- **Updates first.** The Updates tab starts with checking and the update channel, then installing
  FrameWork on the Frame (PC app), then the installed versions.
- **"PC App" throughout.** The PC app's Settings tabs are now **General** and **PC App**, and the
  app calls itself the PC App everywhere it names itself: the window title and subtitle, About,
  Updates (**Update PC App**), the Dashboard's update offer, the tray and the install and backup
  messages. The background service keeps its name, the PC companion service.
- **Dashboard.** **Connections** lists the Frame's address first. **Diagnostics** is split into three
  groups with dividers: load (battery, CPU, GPU, memory), storage (system and user disk) and
  temperatures (CPU, GPU, fan output).
- **Tweaks.** **OSC** is one group: the destination address and port, then the tracking sent over
  it. **Desktop Capture** is one group too, with **Capture Protection** first.
- **About on the Frame works in the headset.** The Frame's installer now copies the license and
  third-party notices beside FrameWork, so **Settings → About** can show them.
- **Documentation.** `docs/` holds the README, User Guide, release notes and third-party notices.
  The Windows installation steps are now part of the User Guide.

# FrameWork v1.1.1-beta.10 (beta) · Arrange your displays

- **Monitor arrangement.** In the PC app, **Systems → Monitors → Arrangement** shows the PC's
  displays as KDE Plasma's or Windows' display settings place them, virtual monitors included.
  Drag a display beside another, for example your monitor in the middle with a virtual monitor on
  each side. Displays snap to each other's edges and middles and never overlap. The pointer crosses
  between displays where they meet. **Undo** puts back the last change. It works with SteamVR closed
  and the Frame away.
- **Visor preview.** The Visor's map now draws each module as the headset shows it: the clock's
  time, the battery, the controllers' batteries, the Command Bar and the Panel's button. The
  summaries under the map are gone.
- **Visor modules.** A module you turn on opens its options under its row. A chevron beside its
  name folds them away, as the Dashboard's cards fold, in place of the **Options** button.
- **Bracer preview.** **Facing** and **Reset View** sit at the top of the preview, and the preview
  takes less space. The "Octagonal Bracer" title is gone.
- **Cleaner pages.** The PC app's Systems tabs, Tweaks, and Settings → FrameWork no longer repeat
  their tab's name as a heading.
- **Settings moved.**
  - **Modules** moved to **Settings → Panel** on the Frame and **Systems → Panel** on the PC.
    Monitors is now one of the modules.
  - The Monitors switches moved from Settings → General into the Monitors module's **Setup**.
  - **About** has its own tab in the Frame's Settings.

# FrameWork v1.1.1-beta.9 (beta) · One Monitors page

- **Monitors settings in one place.** In the PC app, **Systems → Monitors** is a single page. Its
  **Setup** group at the top holds **Frame Integration**, **PC Capture Service**, **Start Monitors
  with SteamVR** and **Default Frame Rate**. Below it are the controls for each monitor, as in the
  headset's Monitors module. The separate PC Capture and Frame Integration tabs are gone, along
  with their duplicate frame-rate controls.
- **Start Monitors with SteamVR on Windows.** The switch is now on Windows too, so SteamVR can
  start Monitors there.
- The PC's own Monitors settings still work while the Frame is away or not streaming.

# FrameWork v1.1.1-beta.8 (beta) · FrameWork PC for Windows

This is beta.7, whose release did not finish publishing.

- **Windows installer.** `FrameWork-PC-Setup.exe` installs FrameWork PC for your Windows account,
  with its own Python and Qt and without administrator rights. It can add a firewall rule so the
  Frame can reach the PC. Updates install beside the running version, and uninstalling offers to
  keep your settings and pairing. [Windows installation](https://github.com/ZoliSoft/FrameWork/blob/v1.1.1-beta.8/docs/WINDOWS_INSTALL.md)
- **Monitors on Windows.** Your PC's displays appear in the headset while SteamVR runs, with
  pointer and keyboard control and resolution changes, as on Linux. Windows asks no sharing
  questions. **Restore Removed Monitors** brings back any display you removed.
- **Virtual monitors on Windows.** The installer's **Install virtual monitor support** option, off
  unless you tick it, adds Virtual Display Driver after one administrator approval. **Add Virtual
  Monitor** can then make monitors that exist only in VR.
- **Themes.** Theme colours are grouped into sections, and the theme **Save** button is back.
- **Transfers.** Sending a file to the Frame no longer sometimes leaves an empty
  `.framework-partial` folder behind.

To test on Windows, download `FrameWork-PC-Setup.exe` and `SHA256SUMS` from this release, check
the file as the Windows installation guide shows, and run it. The guide's "Validating a build"
table lists what to check.

# FrameWork v1.1.1-beta.6 (beta) · First Linux AppImage

- **Linux installation.** `FrameWork-PC.AppImage` brings Python, Qt and the prebuilt Monitors
  helper. It installs the desktop launcher and user services, and keeps existing settings and pairing.
- **Startup preferences.** Set **Start on Login**, **Start Minimized**, and **Start Monitors with
  SteamVR** in the PC Companion settings. Close SteamVR before changing Monitors autostart. The
  headset installer verifies that FrameWork is enabled to start with SteamOS.
- **Easier settings switches.** Click anywhere on a switch row. Slower changes show their progress
  in place while they apply.
- **Apps panel.** The layout padlock is immediately to the left of **+**. The updated User Guide
  shows the new layout and desktop settings.
- **Frame updates.** The key setup controls have been removed from the apps. Previously paired
  private-beta devices can still use their existing Git credentials where configured.

To install or update the packaged PC app during the private beta, download `FrameWork-PC.AppImage`
and `SHA256SUMS` from this release. Verify the checksum, make the AppImage executable, and run it
as your desktop user. [Installation and pairing](https://github.com/ZoliSoft/FrameWork/blob/v1.1.1-beta.6/docs/User_Guide.md#set-up-the-pc-companion)

# FrameWork v1.1.1-beta.5 (beta): transition to packaged updates

- **Update from the existing Beta channel.** This release is available to the tag-based updater
  and introduces checksum-verified GitHub release downloads. The app can still use Git while the
  repository is private.
- **Install directly on Steam Frame.** Download `FrameWork-Frame.run` and `SHA256SUMS` from the
  release. The installer verifies its archive before running the usual Steam readiness checks
  and rollback. The release also includes `uninstall.sh` for reinstall testing.
- **Connect a PC to a Frame.** The guided setup looks for the Frame, uses SteamOS pairing or a
  password to authorize the PC's SSH key, and asks you to confirm the Frame's identity.
- **Resume interrupted transfers.** File transfers, splash images, and startup-video previews use
  checksum verification and keep the transfer speed limit during streaming.
- **PC portability.** The companion service and app have a Windows foundation, and PC control
  requests share one connection to the Frame. Windows installation and Monitors are still in
  development.

# FrameWork v1.1.1-beta.4 (beta): settings from the PC app at any time, and a tidier Panel

A beta, tagged on `dev`. Hardware acceptance is open for the headset-side changes.

- **The PC app's settings no longer wait for a stream.** Streaming, Eye Tracking, OSC and the SteamVR
  compatibility switch can be changed at any time, and the app no longer says the PC companion is
  unreachable: it asks this PC's companion service itself. A change to this PC's SteamVR made while
  it is closed is kept and applied shortly after it next starts. The headset still changes streaming
  settings only while streaming.
- **More can be set while the Frame is away:** eye tracking, modules, sounds, Monitors, the Visor and
  the Bar join the Panel and Bracers. Changes are kept on this PC and sent when the Frame answers. (The
  app reads the Frame's eye tracking settings once, when it first connects to this version.)
- **The Visor is always fixed in view.** The Follow setting is gone; a follow mode in a saved layout or
  backup is ignored.
- **The Panel's padlock is in the navigation rail,** above Dock and under a break. On a short Panel the
  rail's buttons draw closer together, so Settings stays in reach.
- **Diagnostics** shows the CPU and GPU temperatures separately.
- **Shorter:** the Command Bar's settings tab is "Bar", and some Visor and Bracer helper text is gone.

# FrameWork v1.1.1-beta.3 (beta): a spiral in the icon

A beta, tagged on `dev`. Hardware acceptance is open for the headset-side changes.

- **The icon's inner octagon has a spiral:** eight arms start at its centre and each ends at one of its
  points. They follow the theme, and show on the grey Steam bar button and the monitors' white mark.
  The monitors' header changes at the next SteamVR start.

# FrameWork v1.1.1-beta.2 (beta): your theme with the Frame away, and a new icon

A beta, tagged on `dev`. Hardware acceptance is open for the headset-side changes.

- **The PC app keeps your theme while the Frame is away.** It opened in Classic blue until the Frame
  answered; it now keeps the Frame's last theme on this PC and opens in it, and its Systems pages show
  the same theme while the Frame is away.
- **One colour for every PC icon:** the window, tray, taskbar and app launcher icons all take that
  theme, and an update no longer sets them back to blue. Each colouring of the launcher icon has a
  file of its own, so the desktop does not go on showing the old colours.
- **A new icon:** two nested octagons replace the puzzle piece, on Steam's bar, the Bracers, the
  Visor, the monitors' header (from the next SteamVR start) and the PC app.
- **One icon file:** nothing draws the icon from code any more. The Frame and the PC each read their
  own copy of `native/framework.svg`; `docs/ICON.md` is the brief for changing it.
- **Monitors in Passthrough** is one switch. On, monitors stay solid in passthrough and SteamVR's
  camera at the room's edge, which drew over monitors past the play area, is off.
- **Frame Rate** on the headset's Monitors page is compact: its choices across the card and the live
  rates in one line.
- **Move Modules hides again:** locking the Visor after moving modules turns interaction off again
  when unlocking turned it on, so Look modules hide as they should.

# FrameWork v1.1.1-beta.1 (beta): eye tracking that holds its aim

A beta, tagged on `dev`. Hardware acceptance is open: the changes below were measured on the Frame,
and their effect on Look modules needs checking in the headset.

- **The gaze no longer slips while the head moves.** SteamVR places each gaze sample with the
  head's pose predicted about 100 ms ahead (measured on the Frame: the gaze's origin is where the
  head is 100 ms later, to 2 mm). The Visor turned it with the head of now, so the gaze read off
  by however far the head turned in that time, 2 to 7 degrees during an ordinary glance. It now
  uses the same predicted pose, and finds how far ahead from the gaze itself.
- **No flicker from the tracker's fallback samples:** when the tracker cannot tell how far away
  the eyes are focused it gives them as 25 m, and those read a couple of degrees to the side of
  the rest. They are left out while ordinary samples come.
- **The Visor learns from your clicks.** You look at what you click, so each laser click on the
  Panel, Command Bar, Bracer or a Visor card is a calibration point: the last 40 refit a
  correction on top of the calibration, an offset plus a stretch across the view (so the top and
  bottom are corrected each in their own way), newer clicks counting more. Clicks made while
  looking elsewhere, or with the eyes moving, are left out. The fit also allows for distance: the
  tracker sees from a little below the headset's centre, so a click on the Panel (a metre or more
  out) and one on the Visor read a couple of degrees apart, and the Visor takes the correction as
  it is at its own distance. A calibration or quick check starts it again. The log says, once a
  minute, how far off the clicks found the gaze.
- **A look past the Visor's edge counts:** a module's look zone that reaches an edge goes on past
  it, so a glance at a module on the edge that the tracker reads beyond it still shows it.

# FrameWork v1.1.0 (stable): polish across the Panel, Visor and PC app, a Panel that stays drawn, and a quieter SteamVR

The second stable release, cut from `main`. It carries everything in the v1.0.30 betas below (the
Visor and its cards, eye tracking and its calibration, the Bracers' editor, FrameWork updating
itself, and SteamVR left to rest), plus this round. Hardware acceptance remains open for the
headset-side changes.

- **The Panel no longer goes missing on the Steam Dashboard.** It could open (or come back after a
  Steam system menu) without being drawn, until the Bracer toggled it or the Command Bar was
  grabbed. If the open Panel is beside its window but not on screen for 1.5 seconds, FrameWork now
  draws it again (and re-opens the page's menu if the page had closed it), and logs once which step
  held it back.
- **SteamVR no longer streams controller updates to nobody.** Each time FrameWork restarted or
  updated, SteamVR kept sending the old controller feed about 90 times a second until SteamVR
  restarted, each one written to the log (about 4% of a core in SteamVR's web helper, 2% in
  vrserver and 1.5% in the system log, while the headset rested). FrameWork now ends its feed when
  it stops, and the first start after updating ends any left from older versions.
- **No tracebacks when the PC is away.** A monitor request that timed out and then found the PC
  unreachable was logged as an unhandled error; it is now handled quietly.
- **Settings → Visor is shorter.** Its modules are one list: each row has its switch and, when on,
  where it is and when it shows; Options opens its place, visibility, look zone and opacity under
  it. Every hint is a line or so, and the calibration buttons sit under their text.
- **Shorter text elsewhere:** streaming and eye tracking say why rows are locked once, at the top
  of the group; the Diagnostics incidents note, the Monitors notes, the Panel's PC-tabs hint, the
  Bracer editor's notice and the PC app's Settings intro are trimmed.
- **Dropdowns, polished.** In the PC app they open just below their button (no longer over it, so
  their corners do not cut into it), rounded, with padded rows and a chevron that turns up while
  open; menus match. In the headset, every dropdown and disclosure has the same chevron, and the
  lists are rounded with highlighted rows.
- **No white scrollbar corners:** where two scrollbars meet, the corner now takes the theme, in the
  headset pages and the PC app.
- **No dark corners in the PC app's Frame pages:** the settings pane is flush with its frame, and
  the VR Preview's backdrop is rounded like the frame around it.
- **Clearer update errors:** when the Frame's check finds Steam's debugger ports open to the
  network (Steam's Developer Mode turns them on again after a SteamOS update), the message names
  them and gives the command that turns them off; "SSH must accept this PC's key" now shows only
  when SSH itself failed.

# FrameWork v1.0.30-beta.14 (beta): Visor cards for frame timing and more, a quick check for eye tracking, and SteamVR left to rest

A beta, tagged on `dev`. Hardware acceptance remains open: the quick check, the Panel's own place, touch
on the Bracer in a game, the new cards and the headset resting need checking in the headset. The
headset and the PC app's Visor map change.

- **SteamVR rests again (lower CPU and GPU):** since beta.12, FrameWork's eye tracking helper
  stopped whenever the headset went to standby, and a program leaving SteamVR wakes the headset:
  it woke every few seconds (over a thousand times in three hours), keeping SteamVR and the
  compositor busy. The helper now stays connected and rests instead. FrameWork's own processes
  were small throughout (about 3% of one core, no GPU time of their own).
- **Eye tracking Quick Check:** five targets, about 10 seconds, under Visor → Look → Calibration.
  It measures how the headset sits now (the eye tracker's reading turns and shifts a little each
  time it is put on) and corrects for it on top of the calibration, which it keeps. Run it after
  putting the headset on, or when the ring seems off. A full calibration starts again without it.
- **Move the Visor's Panel on its own:** the open Panel's grip now moves the Panel and leaves its
  button where it is. The Panel opens at its new place from then on; Visor → Panel → Beside the
  Button puts it back. The PC app's map shows where it opens.
- **The Visor's Panel stands alone:** it no longer shows the Command Bar (the Visor has the
  Command Bar as its own module).
- **Thumbstick scrolling on the Visor's Panel** (and its Command Bar) while the laser is on it.
- **The Bracer with SteamVR's keyboard up:** SteamVR hides the controllers from other programs
  while its keyboard shows, so the Bracer used to fold away until the keyboard closed. It now stays
  where it was and takes the laser; touch comes back when the keyboard closes.
- **Touch on the Bracer in a game:** moving the tip while touching scrolls the page (sliders,
  colours and things being rearranged still drag); the tip may go well through the panel and
  still touch, since in a game the controllers are drawn under the Bracer; and a ring on the
  panel shows where the tip is, filled while touching.
- **New Visor cards:** Diagnostics, System, Controllers, Network and Notifications, under
  Visor in Settings, each placed, faded and shown (always, while interacting, or on a look) like
  the clock and battery, and moved with Move Modules or on the PC app's map. All start off.
  - **Diagnostics:** SteamVR's frame timing, as its performance graph shows it: the game's frame
    rate against the refresh rate, CPU and GPU frame times against the frame's budget, how many
    frames were reprojected or dropped, and a graph of each (amber over budget or reprojected,
    red dropped).
  - **System:** the Frame's CPU and GPU load, their temperatures and memory in use.
  - **Controllers:** each controller's battery. **Network:** the Wi-Fi signal, band and speed,
    and whether a PC stream is running. **Notifications:** Steam's latest notification, shown for
    10 seconds when it arrives (on Look, whenever you look toward it).
- **Visor actions for the aux button (and knocks):** Visor Access (interaction on or off), Move
  Visor modules, the Diagnostics card (show or hide; it turns the Visor on), Visor on or off, and
  the eye tracking Quick Check.
- **Diagnostics' GPU load:** it read a part of the GPU that always says 0% on the Frame; it now
  reads the real load.
- **The keyboard's pointed-at key in your colour:** with the FrameWork keyboard theme on, the key
  pointed at is now filled in the Hover colour (the Highlight unless chosen). It used to keep the
  fill of the Steam keyboard skin underneath (a dark red in NightShift) and only its outline
  changed. The headset only.

# FrameWork v1.0.30-beta.13 (beta): a gaze ring, sharper eye tracking, FrameWork updates itself, and an Updates tab

A beta, tagged on `dev`. Hardware acceptance remains open (eye tracking accuracy at the corners
and the Frame updating itself need checking in the headset). The headset and the PC app both
change.

- **The gaze ring:** the Visor's gaze dot is now a ring, 0 to 15 degrees (3 by default), and the
  ring is the look: a module on Look shows once any part of the ring is in its zone, and once it
  shows, looking straight at it keeps it shown (it no longer vanishes when you look at it). Show
  the ring while Move Modules is on (the default), always, or never.
- **Sharper eye tracking at the edges and corners:** calibration now shows 25 targets in a 5 by 5
  grid out to the corners (they used to stop short of the edges), and fits a smooth correction
  through all of them instead of one curve per axis, which bent the left and right corners the
  same way. Looking at the top middle no longer reads far outside it. The gaze is smoothed a
  little (quick jumps are not), so the ring is steady. Older calibrations keep working;
  calibrate again to get the new fit.
- **Which way the Visor's Panel opens:** across (Auto, Left, Right) and up or down (Auto, Down,
  Up), under Visor → Panel. A button in the bottom-right corner can open its Panel upward and to
  the left; Auto opens toward the middle, and up when the button is below the middle of the view.
  The PC app's map shows the way it opens.
- **FrameWork updates itself on the Frame:** Settings → Updates on the Frame checks GitHub,
  downloads and checks the update, then asks to Restart FrameWork to install it. No PC is needed.
  While the repository is private, Make Update Key there makes a read-only key for the Frame to
  add once to the repository's Deploy keys (the PC app's Updates tab shows it too, to copy). The
  Frame follows the PC app's update channel, or its own.
- **An Updates tab in the PC app:** the installed versions, Check for Updates, What's New, the
  update channel, and installing FrameWork on the Frame, all in one tab (they used to be in
  Settings → PC Companion). After an update the app no longer closes by itself: it says the update
  is installed and offers **Restart FrameWork**.
- **Tabs in your order:** drag the PC app's tabs into any order; it is kept. The default is
  Dashboard, Utilities, Systems (once Frame Controls), Tweaks, Settings, Updates.
- **Fewer tabs inside tabs:** the Frame's General and System settings are one pane, General; all
  of Tweaks is one pane.
- **A Screenshots folder:** screenshots go to `~/Documents/FrameWork/Screenshots` on the Frame
  (unless you chose a folder), and are copied to the PC's FrameWork folder, under Screenshots
  (Tweaks → Screenshots → Copy to PC turns that off). Both folders are listed in the Folders settings.
  Screenshots taken while the PC is away are copied when it is back.

# FrameWork v1.0.30-beta.12 (beta): the Visor's own Panel, steadier calibration, and FrameWork rests when the headset does

A beta, tagged on `dev`. Hardware acceptance remains open (updated B-12, T-07, V-01, V-04, V-12;
new T-08). The headset and the PC app both change.

- **FrameWork rests when you take the headset off:** a few seconds after the Frame goes into
  SteamVR's standby, FrameWork lets go of the controller feed, stops the eye tracking helper,
  stops asking the PC about its monitors and asks Steam's interface for less, and the headset
  helper checks in four times a second instead of every frame. Put the headset back on and it all
  comes back at once. While in use, the helper's timers now run only while what they serve is
  showing (it used to wake about 180 times a second doing nothing), the Visor's chord waits for
  the controllers instead of checking 30 times a second, and the controller feed stops
  reconnecting every 3 seconds when the controllers are asleep.
- **The Visor's own Panel:** the FrameWork button on the Visor opens a Panel of its own beside it,
  rail first, with the rail next to the button and the tops level. It takes the Panel module's
  opacity, its grip moves it (with the button), and the button stays to close it again. The Panel
  in the SteamVR dashboard is left alone.
- **Steadier eye tracking calibration:** thirteen targets instead of nine (four between the middle
  and the corners), a gently curved fit when it is clearly better than a straight one (an eye
  tracker can read high in the middle and short at the corners), and targets where the eyes
  wandered are left out. The "after" figure is now measured on targets left out of the fit, so it
  is honest. A dot shows where the Visor sees you look for 10 seconds afterwards, to check it.
- **The chord ring fills smoothly:** the Visor's pictures go up through the Vulkan path, so the
  ring no longer flashes while it fills.
- **No black bars on the Bracer's puzzle piece:** the button now stands 2 mm off the cuff, so the
  two no longer fight over which is in front.
- **Keyboard theme:** a colour for the key you are pointing at and one for a pressed key (each
  follows the highlight until you choose one).
- **PC app:** the keyboard's roundness and opacity sliders, its switches and the theme change the
  preview as you move them (a pushed state from the headset now only waits while you are typing in
  a text field).
- **Names keep their capitals:** a boot video or splash image called `FrameWork_HEV_Logo` is listed
  as "FrameWork HEV Logo", not "Framework hev logo".
- Code health: the native helpers build without warnings, leftover code is gone, and the notes
  and docs read without em-dashes.

# FrameWork v1.0.30-beta.11 (beta): eye tracking calibration; the Visor's chord and button work

A beta, tagged on `dev`. Hardware acceptance remains open (updated V-01 and V-10; new V-12). The
headset and the PC app both change.

- **The button chord works when held still:** SteamVR reports a controller only when something
  changes, and the service took a few quiet moments as "nothing held", so a steady hold reset
  itself and interaction never turned on. Held buttons now stay held until they are let go, also
  while the controller feed reconnects.
- **A click is a click while unlocked:** with Move Modules on, a press that does not move no longer
  moves (or pins) the module, and on the FrameWork button it opens the Panel.
- **Eye tracking calibration:** Visor → Look → Calibrate shows a target at nine places in turn;
  look at each until it moves. The fit corrects every look after (an eye tracker can read short,
  or to one side; one measured here read about 80% of the real angle, 4–5° to the left). Settings
  show the error before and after; Reset removes it.
- **Where you look:** while Move Modules is on, a dot shows where the Visor sees you look.
- Free positions are saved and shown to a tenth of a degree (no more 27.100000381469727°).

# FrameWork v1.0.30-beta.10 (beta): Visor eye tracking, Free Place and look zones; the Panel opens to its rail

A beta, tagged on `dev`. Hardware acceptance remains open (updated P-01, V-07, V-08; new V-09 to
V-11). The headset and the PC app both change.

- **Visor eye tracking:** the gaze helper now binds the Frame's eye tracking where SteamVR offers it
  (`/user/head/eyetracking`); before, it bound a path that gives nothing, so Look never saw a gaze.
  The helper logs the eye tracker's active, valid and tracked flags when they change.
- **Free Place:** every Visor module can be placed freely, in degrees from the middle of the view.
  Drag it on the PC map, or turn on **Move Modules** and, in the headset, point at a module, hold
  the trigger and move it. Choosing Free in Place keeps a module where it is. Modules stay inside
  the edges.
- **Look zones:** a Look module shows when you look into its zone: the module and a number of
  degrees round it (6 by default, 0 to 30), never outside the edges. Set it with the Look Zone
  slider, or drag one side of a zone on the PC map. The headset's edge frame shows the zones for a
  few seconds after a change and while Move Modules is on.
- **Exact placement:** each module's corners, as you see them, now sit on the edges (before, its
  middle did, and a corner could reach past). The PC map draws the view as the headset does, with
  the same placement and the Command Bar at its real size, zoomed to your edges.
- **The Panel opens to its rail:** the puzzle piece opens the navigation rail alone; the Panel
  slides out once you choose a module. The PC app's VR Preview does the same.

# FrameWork v1.0.30-beta.9 (beta): the Visor in Frame Controls

A beta, tagged on `dev`. Hardware acceptance remains open (new check V-08). A PC app change: the
headset looks and works as in beta.8.

- **Frame Controls → Visor (PC app):** the Visor has its own tab beside Panel, Command Bar and
  Bracers. Its settings are on the left; its VR Preview is a map of your view: the edges' frame
  in degrees, each module where the headset puts it (the Panel at its side and the way it opens,
  cards in their corners, the clock and battery in the Command Bar while it is on), Look modules
  with the part of the view a look shows them from, and a summary of follow, distance, the
  chord, whether interaction is on and whether eye tracking is working. It follows changes made
  in the headset.
- The Visor's settings moved from Settings → FrameWork to that tab, as the Panel's, Command
  Bar's and Bracers' did; the headset's Settings still has its Visor tab.

# FrameWork v1.0.30-beta.8 (beta): Visor edges; show on a look

A beta, tagged on `dev`. Hardware acceptance remains open (new checks V-06 and V-07).
The overlay changes load with the next normal SteamVR restart on the Frame.

- **Hard follow is the Visor's default.** Soft is still a choice under Follow.
- **Visor Edges (Settings → Visor):** how far out the Visor reaches, in degrees from the middle
  of your view: Sides (10–60°), Top and Bottom (5–50°); 30°, 20° and 20° to start, wider than
  beta.7. The Panel button, Command Bar, Panel and cards sit with their outer edges on those
  lines, at any distance. A frame shows where the edges are for 4 seconds after each change, so
  you can push them out to the limit of what you see.
- **Show on a look (eye tracking):** each Visor module's Visible setting gains **Look**: the
  module appears when you look toward its place and stays a moment after you look away (both
  times are settings; 0.3 s and 1.5 s to start), and shows all the time while interaction is on.
  The Look group says whether eye tracking is working. Gaze is read by a small separate helper
  that takes no controller input, started only while a module is set to Look. Needs Eye
  Tracking on in the Frame's Settings → General.

# FrameWork v1.0.30-beta.7 (beta): the Visor; a themed keyboard

A beta, tagged on `dev`. Hardware acceptance remains open (new checks V-01 to V-05 and T-07).
The overlay changes load with the next normal SteamVR restart on the Frame.

- **The Visor (Settings → Visor):** FrameWork in view wherever you look. The Command Bar mounts
  at the top or bottom of the view and grows away from that edge as its cards open (down from the
  top, up from the bottom). The Panel mounts at the left or right as its FrameWork button and
  opens from there toward the middle. With the Command Bar off, the clock and battery are cards
  at any of eight places. Soft or Hard follow, distance, and each module's visibility (always, or
  only while interacting) and opacity are settings.
- **Interaction by button chord:** the Visor takes the laser only while interaction is on, so a
  game keeps the controllers. Hold both grips and L3 + R3 for 2 seconds to turn it on (a ring
  fills while you hold), the same again to turn it off; it also turns off after 20 seconds
  unused. The buttons (up to four, either hand), the hold (Instant to 5 seconds) and the timeout
  are settings. The game still sees the chord's presses.
- **Steam's keyboard in FrameWork's style (Customization → Keyboard):** a style (Glow, Flat,
  Outline, Raised), key roundness, key and background opacity, and six colours that follow the
  theme unless chosen. Off gives Steam's keyboard back exactly.
- Settings with six or more tabs use slightly smaller tab names so they fit.

# FrameWork v1.0.30-beta.6 (beta): the VR Preview stays drawn; themed tab focus

A beta, tagged on `dev`. Hardware acceptance remains open.

- **Frame Controls and its VR Preview no longer go blank after the window is minimized, the
  screen sleeps, or another tab is open for a while.** Two causes, both from code the pages share
  with the headset menu: they closed when Chromium reported them hidden, and after five minutes
  hidden their watchdog closed them, since Chromium then runs a hidden page's timers about once a
  minute and the page's own keep-alive looked stale. Either way only reopening the window brought
  them back. In the PC window, which opens and closes its pages itself, both now stand down.
- **No more purple or blue line under PC app tabs.** KDE's Breeze style marks a focused tab with
  a line in the desktop's accent colour, which the FrameWork theme did not cover. The PC app now
  gives Qt the theme's accent, so focus marks, text selection and links follow the theme.

# FrameWork v1.0.30-beta.5 (beta): Frame Controls draws again by itself

A beta, tagged on `dev`. Hardware acceptance remains open.

- **Frame Controls and its VR Preview no longer stay blank.** The processes that draw the window's
  Frame Controls and VR Preview can end while the window stays open (seen when SteamVR started),
  which left both blank until the window was closed. The window now notices, draws them again
  within a second, and records the reason in the journal ("render process ended"). If they keep
  ending, the window says so and Refresh starts them again.

# FrameWork v1.0.30-beta.4 (beta): Bracers and Panel settings, set up from the PC any time

A beta, tagged on `dev`. Hardware acceptance remains open (new checks B-10 to B-12 and D-11).
The overlay changes load with the next normal SteamVR restart on the Frame.

- **Frame Controls works without the Frame.** The PC app remembers what the Frame last sent, so the
  Panel and Bracers (their settings and the VR preview) stay available while the Frame is off,
  asleep or out of reach, including after closing and reopening the window. Panel and Bracer
  changes made then show at once, are kept on the PC, and are sent to the Frame by themselves when
  it answers again; if it refuses one, the window says which. Other changes still need the Frame.
- **The Bracer's move handle always shows.** Turning on editing from the Bracer's own Edit / Lock
  button left the four-arrow handle without its picture: it could be grabbed but not seen. It now
  turns to face you wherever the arm is held, and starts on the Bottom-inner rail of either arm
  (Bracers saved before move there once; Reset Handle goes back to it).
- **Handle Rail opens in the headset.** Its list is now the panel's own, like the other lists; the
  browser list it used could not open inside the headset's panel.
- **Easy Setup for two Bracers.** Bracers → Fit → Mirror to Secondary (or Mirror Primary on the
  secondary) places the other Bracer as the primary's mirror image on the other arm: where it sits,
  its body and its handle. Its buttons and behavior stay.
- **Panel settings are one page** (Appearance, Docking and Apps), like the Command Bar's and the
  Bracers'. NavBar Side is gone from Settings; a side chosen before stays as it is.
- The Bracer settings are called **Bracers** throughout, including the PC's Frame Controls tab.

# FrameWork v1.0.30-beta.3 (beta): the Monitors helper updates with FrameWork

A beta, tagged on `dev`. Hardware acceptance remains open.

- **PC updates now update the Monitors helper.** Until now the PC install only rebuilt the helper
  that draws your monitors in VR when asked to by hand, so v1.0.30-beta.2's Monitors changes
  (placement, bending around the middle, buttons below, Bring In Front of Me) never reached it.
  When Monitors is installed, an update now rebuilds the helper whenever what it is built from has
  changed (about 10 seconds), and leaves it alone otherwise. The new helper starts with the next
  SteamVR start, so **restart SteamVR after this update**. If it cannot be built, the update still
  finishes and the installed helper stays.
- The helper is built against Valve's OpenVR SDK header (v2.15.6, BSD-licensed), now included with
  FrameWork, so the PC needs no OpenVR SDK installed.

# FrameWork v1.0.30-beta.2 (beta): monitors stay put, bend from the middle

A beta, tagged on `dev`. Hardware acceptance remains open (Monitors checks M-05 to M-07). The new
monitor helper starts with the next normal SteamVR start on the PC.

- **Monitors keep their place, and come into view after a playspace change.** Monitors reopen where
  they were as long as the playspace is the same one. After a new playspace, or a reset that moves
  it, they open in front of you, arranged as before. A newly added monitor opens in front of you,
  beside (not over) the ones shown. **Bring In Front of Me** in Monitors does this at any time; the
  first run of this build only records the playspace, so use it once if your monitors are out of
  view.
- **Bending keeps the middle where it is.** Pulling either end's bend handle of a linked row, or
  changing Curvature, brings both ends in equally and leaves the middle of the row (or the monitor)
  in place; there is no need to reposition afterwards. Stacked rows keep their middle column.
- **The buttons sit below the monitor.** Move, add, hide, lock, remove, link and FrameWork are in a
  row below each monitor or linked group, clear of a Panel or Command Bar docked on top.

# FrameWork v1.0.30-beta.1 (beta): the window opens where you left it

A beta, tagged on `dev`; the first under the Beta name. Hardware acceptance remains open.

- **FrameWork PC's window opens where it was closed.** Since v1.0.30-test.1 each window is a new
  process, and on Wayland an app cannot place its own window, so it opened wherever KWin chose.
  On KDE the app now adds a KWin rule (FrameWork PC: open the window where it was last closed) that
  remembers the window's position and size; dialogs are not affected. KWin keeps that place while
  it runs (reopening, tray restarts and updates); after logging in again the window opens at KWin's
  default place with its saved size. Elsewhere the app restores its size and maximized state itself
  (and its position on X11).
- The keep-alive tests no longer write KDE settings on the PC that runs them.

# FrameWork v1.0.30-test.1 (beta): Beta channel, a lighter tray, kept connections

A beta, tagged on `dev`. It is the bridge release: v1.0.29 still calls the channel **Test** and
sees only `-test` tags, so this one carries that name. Choose Test in Settings → PC Companion →
Update Channel on v1.0.29 to get it; afterwards the setting reads **Beta** and later betas are
`vX.Y.Z-beta.N`. Hardware acceptance remains open.

- **The Test channel is now called Beta.** A saved Test choice becomes Beta.
- **The tray is its own small process.** FrameWork PC's tray no longer loads the web engine (about
  60 MB instead of about 500 MB); the window runs as a separate process that ends when you close
  it, giving its memory back. The tray icon no longer blinks when the window closes. With Keep
  Running in the Tray off, closing the window still ends FrameWork PC.
- **The Frame keeps its connection to the PC.** Requests to the PC companion reuse one encrypted
  connection instead of a new one (with its certificate check) every few seconds, which was
  most of the link's idle cost on both devices. If the PC restarts, the next read reconnects; a
  change that may already have arrived is never sent twice.
- **Frame updates skip the native build when nothing changed.** The Frame install reuses the
  installed release's panel, Controls and clipboard helpers when their sources and the Frame's Qt
  libraries are unchanged, saving about 20 seconds; they are built only when needed. This
  update builds them once and records what they were built from.
- The tray menu's Refresh is gone (the tray refreshes its status by itself); Open FrameWork,
  Restart Steam + SteamVR and Quit remain. The tray icon follows the Frame's theme as the window
  last saw it.

# FrameWork v1.0.29 (stable): Update channels, Update Both, What's New

The first stable release, cut from `main` (see [RELEASING.md](RELEASING.md)); hardware acceptance
remains open. It also carries everything from v1.0.22 to v1.0.28 below.

- **Update channels.** Settings → PC Companion → Update Channel: **Stable** (the default) offers
  stable releases (`vX.Y.Z`, from `main`); **Test** also offers test releases (`vX.Y.Z-test.N`, from
  `dev`), whichever is newer. A test release comes before its stable release, so Test moves on to
  the stable release when it ships. Earlier apps never see test releases.
- **Update Both.** When the Frame and the PC companion are both out of date, the offer is one
  button: the Frame first, then the PC companion, whose restart comes last. If the PC part fails,
  Try Again redoes only it.
- **What's New.** The update offer and Settings show the release notes since the installed
  version, read with the release's own details.
- **A failed PC companion update leaves the installed version.** The installer copies the files,
  service units and launcher entry it replaces, and puts them back if any step fails (including
  the new tray not starting). The copy stays as `framework-pc.previous`.
- Behind the scenes: tests run on GitHub for every push (CI), one command moves the version
  everywhere, static checks run with the tests, and the PC app names its tabs instead of numbering
  them.

# FrameWork v1.0.28 (development): The PC Bracer preview keeps facing the Bracer

Tagged on `dev` (November 20); hardware acceptance remains open.

- **Frame Controls → Bracer's 3D preview keeps its buttons on the outside.** The camera was aimed
  at the FrameWork button's rail once and kept. When the Bracer's data changed under it (a refit in
  the headset, the other arm, the fit sliders, the button on another rail) it looked from the old
  side, and the buttons sat on the far faces, inside the shell, until the other Bracer, Reset View
  or the rail arrows aimed it again. It is now aimed again whenever any of those change, keeping
  the turns made with the mouse.

# FrameWork v1.0.27 (development): Closing to the tray works from a menu launch

Tagged on `dev` (November 20); hardware acceptance remains open.

- **Keep Running in the Tray works however FrameWork PC was opened.** Opened from the app menu with
  nothing in the tray, closing its window quit it: KDE runs a menu-launched app in a systemd unit of
  its own, which the app took for its tray service, so it exited for a restart that never came.
  Only `framework-pc-gui.service` (now marked by `FRAMEWORK_PC_TRAY_SERVICE=1`) exits that way, and
  a menu launch with nothing running starts the tray service with its window open, so there is
  always one copy and it is the tray one.
- The tray menu's "Quit tray" is now "Quit FrameWork PC".

# FrameWork v1.0.26 (development): Update test

Tagged on `dev` (November 20) only to exercise v1.0.25's new updaters: no behaviour change.

# FrameWork v1.0.25 (development): One-press updates that show their progress, tray option

Tagged on `dev` (November 20); hardware acceptance remains open. Its own update runs through the
previous version's updater: the new one is used from the next update on.

- **Frame updates show what they are doing.** Choosing Update starts it at once: the readiness
  check, copy, install and pairing run in one go (no Developer Mode checkbox for an update).
  `install.sh` announces each stage (building the native panel, restarting FrameWork, waiting for
  Steam's UI) and the dialog shows them as they happen with a seconds count, and the log fills in
  live. It ends by saying FrameWork is running and that SteamVR did not need restarting (it never
  does: FrameWork restarts on the Frame, so its panel closes and comes back). An update took about
  35 seconds with no sign of progress before.
- **PC companion updates are one press.** Update PC Companion downloads, installs and restarts
  FrameWork PC, whose window opens again with a note of the version now running (the tray service
  starts hidden; the updater leaves a short-lived note asking for the window). While SteamVR runs on
  the PC the restart waits for a press instead: restarting the companion ends its SteamVR
  connection, which can interrupt a running game.
- **Keep Running in the Tray** (Settings → PC Companion → This App, on by default): off, closing
  the window quits FrameWork PC; the companion service keeps running. The restart that frees the
  web views' memory after closing to the tray is no longer logged by systemd as a failure.

# FrameWork v1.0.24 (development): A tidier PC Dashboard, visible size choices

Tagged on `dev` (November 20), the second update installed from the PC app; hardware acceptance
remains open.

- **A tidier PC Dashboard.** Frame Connection repeated Connections, so its address is now a row
  of Connections (the Frame's status no longer runs the address into its pill) and the widget is
  gone. Tweaks only held Capture Protection, which is a switch on Desktop Capture now, beside
  Auto-Restart When Stuck. A saved Dashboard shows Connections and Desktop Capture in their place.
- **Size choices:** the chosen size (S, M or L) fills its octagon. The highlight was drawn behind
  it, where L's octagon covered it.

# FrameWork v1.0.23 (development): Command Bar settings of its own, upright layout icons

Tagged on `dev` (November 20) to test updating the Frame and the PC from the PC app (both updated
from the app); hardware acceptance remains open.

- **Command Bar settings of their own.** The PC app's Frame Controls has three parts: **Panel**,
  **Command Bar** and **Bracer**. Command Bar holds the bar's switch, Hide Migrated System Tools,
  Clock and Battery Size, its items, and its docking (Command Bar Gap, Width, Return Command Bar).
  In the headset, Settings has a **Command Bar** tab between Panel and Bracers. Panel → Docking
  keeps the panel's own gap and Reset Panel.
- **Bracer layout icons point the way they do on the arm.** The layout grid turned each icon by
  the button's rotation alone, so a Bracer that needs All Button Rotation -180° to look upright on
  its arm (often the left) showed every icon upside down. Each icon's direction now comes from the
  button's position on the arm, as in the 3D preview and the headset.
- **Large files split** (no behaviour change): the service's RPC actions in `framework/rpc/`, the
  PC app in `pc/pc_gui/`, the panel script built from `modules/dock_folders/ui/`, and the native
  panel's parts in `native/overlay/`.
- Also since 1.0.22's first notes: the Bracer settings overhaul (named rails, the layout grid, Add
  Buttons), Dashboard switches, and the PC app's idle CPU (about 19.5% → 0.1–0.3% of a core).

# FrameWork v1.0.22 (development): Quiet networking, backups, passthrough and Chaperone

- **Names: FrameWork Panel, FrameWork Bracer and FrameWork Command Bar.** The wrist menu is now
  the Bracer and the Control Bar the Command Bar everywhere they are named (settings, SteamVR's
  overlay names, logs). Saved settings are unchanged.
- **The Bracer's arm stays out:** closing a module (its arm button again, its ✕, or from the PC)
  closes only the module; the arm's buttons stay out until the FrameWork button is pressed again.
  Closing a module from the PC's preview used to retract the whole arm in the headset. Settings →
  Bracer → Arm Buttons can retract it by itself instead: **Retract When Out of View** (once the
  wrist has been turned away for 1.5 s, open module and all) and **Retract After** (10 s to
  5 min with no module open and nothing touched or held). Both are off by default.
- **The Panel slides from its rail:** opening a module from the collapsed Panel slides it out of
  the navigation rail, and closing it (✕, or its rail tab again) slides it back in. In the
  headset, frames are copied at about 60 fps while it moves. It follows the system's reduced-motion
  setting, and the PC app shows the same.
- **Theme cards:** at some Panel widths the theme cards in Customization were narrower than their
  four colour dots, which spilled out of the cards' right side. The cards are now never narrower
  than their dots, and the dots shrink rather than overflow.
- **Out of the way of the PC's tabs:** while one of the streaming PC's tabs (Desktop, Library or
  Settings) is selected in the SteamVR Dashboard, the Panel and the Command Bar step aside (a free
  Command Bar too): docking does not attach properly to those tabs. They come back on any other tab,
  and the FrameWork button shows them anyway. Settings → Panel → **Hide Over PC Tabs** turns it off.
  The tab is read from Steam's own tab list (the PC's tabs are told apart from the Frame's own tabs
  as the bar does).
- **The Bracer on the PC:** Frame Controls in the PC app has two parts, **Panel** (as before) and
  **Bracer**. The Bracer view shows whether it is showing, open, and on a tracked controller now,
  and a live **preview** drawn to scale, laid out as you see it on your wrist: the arm's buttons
  run from the FrameWork button away from the hand (left of it on the left hand, right of it on
  the right). Its buttons work as in the headset: the FrameWork button extends and retracts the
  arm, an arm button opens its module on the panel above, and that panel is the Bracer's real page,
  at its size and text size, usable from the PC. It moves as the headset's does, at the Bracer's
  Animation speed: the arm's buttons come out from under the FrameWork button together, growing as
  they go, then the panel slides up out of them; closing, the panel slides back down (down first
  when switching modules), and retracting takes the panel down, then the arm back in. **Mirror in the Headset** (on by default) opens the
  same in the headset and lets the preview follow the headset. **Buzz** finds the controller it is
  on, and all of its settings follow. The same settings stay in the Panel's Settings → Bracer, in
  the headset and in the PC app's Panel view, and on the Bracer's own Settings page.
- **Encrypted PC companion connection:** the Frame's requests to the PC companion used plain
  HTTP with the pairing token in clear text. The PC now makes its own TLS certificate, and the
  pairing the Frame receives over SSH carries its SHA-256 fingerprint. The Frame connects only to
  a PC presenting exactly that certificate, and sends the token only after it matched. From the
  network the companion now answers only TLS; plain HTTP works only on the PC itself (the desktop
  app). An older pairing is upgraded by the desktop app the next time it reaches the Frame.
  Settings → Frame Connection → **Pair Again** makes a new token and certificate, so any old copy
  stops working.
- **File transfers you can follow, stop and trust:** transfers between the PC and the Frame now
  use rsync over the same SSH connection, one file at a time, with a live percentage and speed.
  **Cancel** keeps what arrived and **Resume** continues from there. Each file is checked by
  SHA-256 on both sides after it lands, and a copy that differs is removed. When names already
  exist you choose **Replace**, **Keep Both** ("name (2).ext") or **Skip**. While the Frame streams
  from the PC, transfers are held to 20 MB/s so the stream keeps its bandwidth.
- **Safer backup restore:** restoring a backup first saves both devices' current settings as a
  "before-restore" backup, restores the Frame, and only then writes the PC's settings, all of
  them or none. If the PC's settings can't be written, the Frame's are put back.
- **Optional automatic repair of a stuck PC Desktop capture:** off by default (Dashboard → Desktop
  Capture → Restart Automatically When Stuck). It restarts Steam and SteamVR only after the capture
  has been stuck for 20 seconds, never while a game runs, at most three times a day and 30 minutes
  apart. Three minutes later it records whether the restart fixed it.
- **Incident Capture (Diagnostics):** off by default. While on, the readings Connection Health
  already takes are kept for one minute. A serious stream, Wi-Fi or PC event saves that minute,
  the next 30 seconds, nearby events, the PC's status and a short log tail, with addresses,
  e-mails, tokens and home folders removed. At most 20 a day and one per 5 minutes, kept 7 days,
  5 MB in all. View, export (to Logs) or delete them on the panel. The PC's **Get Logs** brings
  them back with a timeline lining Frame incidents up with the PC's own logs.
- **Performance profiles (Cooling → Performance):** Stock, Responsive (GPU floor 500 MHz),
  Balanced Battery (GPU ≤ 770 MHz, CPU ≤ 2.5 GHz) and Battery Saver (GPU ≤ 629 MHz,
  CPU ≤ 1.95 GHz). Every value comes from the Frame's own frequency tables and never exceeds
  stock; governors and thermal limits are untouched. The root Cooling controller applies them and
  writes the hardware's own limits back whenever it stops; sysfs resets at reboot anyway. Needs
  the Cooling controller reinstalled. `tools/perf_suite.py` now records which profile was active.
- **Controls (new module): the aux button, knocks and headset taps.** Off until turned on. It
  replaces Frame Aux Shortcuts and KnockThru with one small helper (`native/framework_input`)
  that SteamVR runs alongside FrameWork:
  - **Aux button:** press once to five times, or hold, each with its own action: passthrough
    on/off, passthrough style, passthrough while held, mic mute, VRChat mute (OSC), media keys,
    screenshot (also into Steam), recenter, SteamVR dashboard, SteamVR's performance graph,
    brightness steps, the FrameWork Panel, SteamVR's own aux action, or your own commands. There
    are no actions that drive other apps (Frame Perf Overlay, frameeyeosc): what they did comes to
    FrameWork itself, and a saved Frame Perf Overlay press becomes the performance graph. The button is taken from SteamVR only while the helper runs and
    is given back on every exit (including crashes, and by `frameworkctl.py aux-restore`). With no
    controllers on, it can stay SteamVR's head-pointer select.
  - **Knocks:** controllers together, on a surface or on the headset, twice or three times, each
    with its own action (passthrough by default). Calibrate each kind in the panel (record ten,
    check it, saved automatically with Undo); a game can be set to ignore knocks. Each calibration
    knock buzzes once if it counted and twice if not, and the panel says why: no pause before it,
    the controller moving, too small a swing, too quick, the wrong kind, or too light (with its
    strength against what is needed).
  - **Passthrough switching is confirmed against SteamVR itself** (its events in a game, its
    setting in SteamVR Home), one change at a time. Steam's Room View button, which toggles, is
    pressed only when SteamVR's message cannot be sent; pressing it after a slow confirmation
    had undone the switch (on, then straight off).
  - **Headset taps:** twice or three times on the headset (off by default). A tap that was
    really a knock is not counted twice.
  - **Take over:** one button copies what Frame Aux Shortcuts and KnockThru are set to do,
    including the knock calibration, then stops and unregisters them. Nothing is deleted. Passthrough is switched through SteamVR's own message, confirmed, and
    falls back to pressing Steam's Room View button.
  - Buzz and sound confirm each action, and a failed one buzzes three times. Twenty seconds of
    motion can be recorded to Logs for reports. Knock detection and its thresholds are ported
    from KnockThru and tested against its Steam Frame recordings; see `THIRD_PARTY_NOTICES.md`.
- **Text entry on the wrist panel:** text fields on the wrist's panel open SteamVR's keyboard,
  as they do on the dashboard panel.
- **Fewer start-up warnings:** the native panel asks Qt for software rendering outright, so
  Qt's failed attempts at OpenGL contexts no longer log warnings at every start. `doctor` now
  says whether the panel helper is running.
- **Games keep their controllers while FrameWork is on screen:** SteamVR's laser takes the
  controllers away from the game whenever a visible overlay asks for it. The wrist button (with
  laser Button Input), the wrist panel, its handle and lock, the main panel and the Control Bar all
  asked for it just by being shown, so seeing the wrist icon froze the game's input. Now they ask
  only while a controller points at one of them. FrameWork casts a ray from each controller's tip
  (the place SteamVR's laser starts from), with a narrow cone of rays around it so edges and small
  buttons count. The laser stays on for a moment after you look away, and for as long as a press or
  a laser carry lasts. Touch input never takes the laser. Pointing away gives the controllers
  straight back to the game. A game's own in-game laser still can't click SteamVR overlays, so use
  SteamVR's laser or touch.
- **The PC's Desktop, Library and Settings tabs can be grouped again:** Steam's November 2026
  update replaced the connected PC's two bar tabs (Desktop and Steam) with three (Desktop,
  Library and Settings). FrameWork recognised only the old pair, so the PC tiles stopped matching
  and the new tabs could not be added. All three are recognised now, and Hide Original Icons
  covers them. Desktop keeps its old identity, so Desktop tiles saved before the update work
  again unchanged. A saved PC Steam tile stays unavailable, because that tab no longer exists.
- **No more SteamVR crashes from FrameWork's settings reads:** FrameWork used to open and close a
  SteamVR connection for every settings read and device list, about every 15 seconds on the PC
  while the Frame was connected. Each time a connection closed, VR Link tore down its swap
  textures, and on November 13 that faulted the GPU mid-game and took SteamVR down. Now each side
  (PC and Frame) holds one connection for the whole SteamVR session, which closes only when
  SteamVR quits. If that connection ends unexpectedly, FrameWork waits two minutes before opening
  another one, so it can never loop. The PC also reads its VR Link settings for status updates
  straight from SteamVR's settings files, without connecting at all. Changing a setting, the
  Devices tab, Tweaks and Customization all use the held connection.
- **PC Dashboard, one pane of truth:** the Diagnostics widget shows Battery, CPU Load, GPU Load,
  Memory Used, System Disk Free, User Disk Free, CPU Temp, GPU Temp and Fan Output, each with a
  meter (from one Frame request that also serves Cooling). Cooling has a button for each saved
  custom profile (such as Aggro) beside the built-in four. No widget sends you elsewhere: the
  "Open <Module>" buttons are gone. Connections and Desktop Capture can be removed like any widget
  and added back; widgets already on the Dashboard are greyed out in Add Widget.
- **Apps folders:** any number can be open at once, and which are open is kept in the Frame's
  settings (across restarts, and the same in the PC's Frame Controls).
- **Dock on the navigation rail:** the dock-beside-window toggle moved from the Control Bar to the
  rail, just above Settings. The Control Bar keeps its detach-from-panel button.
- **Performance suite (`tools/perf_suite.py`):** on the Frame, records each process group's CPU
  and GPU time, GPU load and clock, temperatures, fan, pressure, FrameWork's memory and SteamVR's
  frame timings (`tools/perf_timing`, read-only) while it moves the panel through scenes, then
  restores the panel and prints a summary with provisional budgets.
- **Themes set the passthrough tint:** every theme now has a Passthrough colour (a hue, as
  SteamVR's Room View takes it), shown as the set-apart fourth swatch on its card. Customization →
  Room → **Match Tint to Theme** (which replaces Match Tint to Content) makes the theme in use set
  the room's tint, following theme changes and theme edits; picking a colour by hand turns it off.
  Built-in themes can now be edited as well as custom ones (Edit Theme opens the theme shown):
  only the changed colours are kept, the card carries a pencil mark, and **Reset to Default**
  (tap twice) brings back its own colours. Custom themes made before this take their accent's hue.
- **Customization, Tweaks and Settings redesign:** the three pages share one layout. Each opens
  with a tab bar (Customization: Theme, Room, Startup; Tweaks: Streaming, Eye Tracking, PC
  Desktop; Settings: General, Panel, Wrist, System; the tab shown is remembered), then titled
  groups of rows: a setting's name and a one-line hint on the left, its control on the right.
  Choices are joined segmented controls, numbers are `− value +` steppers, sliders show their
  value, colours are a swatch that opens the picker, and the long explanations are one-line
  hints. Tweaks shows at its top whether streaming settings can change now, the PC companion's
  state, and a stuck PC Desktop capture with a button to its tab. The Control Bar's switch, items
  and sizes moved from General to Panel; Exit FrameWork and the version are under System. The
  focus fix is called Capture Protection on both devices.
- **PC app, one look with the Frame:** the header battery shows the Frame's plug with a bolt
  while charging (a check mark when plugged in but not charging), drawn with the Frame's own
  glyph. Settings and Utilities use the Frame's groups and rows (Settings in a centred column;
  the derived content folders listed under each root); the tabs are styled like the Frame's tab
  bar. Dashboard: Connections shows status pills; Desktop Capture and the Tweaks widget use the
  Frame's words (Ready, Starting, Running, Stuck); widget readings load as soon as the Frame
  answers instead of after 15 seconds; the widgets' remove button shows its ×.
- **Wrist menu:** pressing the wrist button extends module buttons down the arm (Apps,
  Cooling, Diagnostics and Settings by default; choose which and their order in Settings > Wrist
  Button > Arm Buttons). Touching one raises its module (Settings too) in a panel standing on the
  arm; touching it again, or the module's close button, lowers it back in. Panel Input chooses
  how the panel is used: by touch (a tap clicks, moving the tip scrolls, and holding still for
  half a second presses and drags), with SteamVR's laser (which points at the panel rather than
  a game while it is up), or both (the default). The wrist and arm buttons play the panel's tap
  sounds, and the panel's own sounds play on the wrist as well. The arm buttons follow the arm however the wrist button is turned
  (Rail Direction turns their route); the panel stays upright on the side of the arm that is up
  when it opens. Settings for the arm buttons' size and spacing, the panel's size, text size,
  position, rotation and input, and the animation speed (or off). All motion is the helper moving and cropping surfaces, so the pages are not repainted
  to animate. The panel's page is made on first use and let go after 5 unused minutes. Text
  fields cannot be typed into on the wrist yet.
- **Wrist Side and Reset Wrist Menu:** Settings > Wrist Button > Wrist Side switches the button
  between the inner wrist and the back of the wrist (like a watch). Each side keeps its own
  button, arm button and panel position, so switching back returns to where you left it. Reset
  Wrist Menu (with a confirm) returns the sizes and the current side's position to their start;
  the hand, side, arm modules, panel input and animation stay. The panel now opens on the side
  of the arm that is up as you look at it (your head's up, not the room's), so it reads upright
  with the wrist turned over. New installs start on the inner wrist.
- **Button Input and moving the wrist menu by hand:** Settings > Wrist Button > Button Input
  chooses touch, SteamVR's laser or both for the wrist and arm buttons (touch by default, as the
  laser points at them whenever the button shows). Move by Hand: Unlocked, hold the tip on the
  wrist button for half a second to pick it up with its arm buttons and panel, move it, and hold
  still to put it down; hold an arm button to swing the row round the wrist button; a handle
  under the open panel moves the panel (hold). Picking up by touch works whatever Button Input
  is. With the laser, press, drag and let go of the trigger instead (the laser slipping off what
  it carries doesn't drop it); a quick click still presses. Lock again in Settings. Moved places are saved as the same
  settings the buttons in Settings change.
- **Arranging the wrist menu, made visible:** with Lock Position off, the wrist button and arm
  buttons wear a dashed ring, a card under the arm says what can be held and moved, and a Lock
  button beside the wrist button locks everything again in one touch. The panel is moved by a
  tab on its top edge with the panels' usual pill handle. Set Default Location remembers each
  side's arrangement, and Return to Default Location brings it back after a stray move.
- **Settings in categories:** Modules and Control Bar, Interface, Panel and Control Bar, Wrist
  Menu, Wrist Menu Buttons and Panel, Apps, and Storage and Backup, each closed until opened
  (and remembered). The wrist menu's position and turn steppers are gone (things are placed by
  hand); its sizes use the usual S/M/L frames, its on/off settings are slider switches, and
  Animation reads Off, Slow, Normal, Fast.
- **Wrist menu ready from the start:** the wrist's panel no longer says "Connecting to
  FrameWork" until the dashboard panel has been opened (its page is given the latest state as it
  loads), and the wrist and arm buttons wear the theme's colours from the start (the theme is
  applied while the panel is still closed).
- **Arm buttons follow the viewing angle:** they show and hide with the wrist button (they
  used a 25° wider angle); an open panel still stays up a little longer for reading.
- **PC companion found again:** newer Steam clients stream on TCP 27037; the Frame now finds the
  PC from a connection on 27036 or 27037.
- **Dialogs stay on the panel:** confirmations such as Exit FrameWork are centred on the visible
  panel, not the whole page behind it (which can be wider or taller with the Control Bar).

- **Wrist button (first step):** FrameWork's icon, in the current theme, on the back of
  the left controller (the right in Settings). It shows only while its face is turned toward
  you, within a viewing angle set in Settings, and is pressed by touching it with the tip of
  the other controller: no laser, so a running game keeps its input. Touches count only while
  it shows, and only after the other controller has moved away since it appeared. A press opens
  or closes FrameWork, as the taskbar's FrameWork button does, with or without the Steam
  dashboard. Settings > Wrist Button: on/off, hand, size, viewing angle, touch distance (how
  close the tip must come, 0.5–6 cm), its position on the controller (X across, Y height, Z
  along the arm) and its rotation about each of those axes; on the right hand it is placed as
  the mirror image. The tip is found from SteamVR's model of the pressing controller (its
  "tip" part), falling back to the controller's front 15 cm. The journal logs each press and
  each touch that came close without pressing, with the closest distance. It is drawn once per look; at rest it costs one pose read per frame. The helper
  now needs Qt SVG (`Qt6Svg`), which SteamOS includes.

- **Performance:** the headset panel copied and SHA-1-hashed its whole page 4 times a second
  at idle and 20 times a second during any laser movement or scrolling (12% of a core idle,
  over 60% in use, measured on the Frame). It now copies only when the page reports a change,
  for a moment after input, or every 2 s. A fast fingerprint replaces SHA-1. Unchanged polls
  and state pushes no longer rebuild the page, scrolling is composited and instant, the idle
  audio stream is suspended, and the closed panel's event loop slows down. Closed: 0% measured.
  Scrolling and laser movement reach the page at most 20 and 30 times a second, and laser
  movement alone no longer starts copies. Only the visible panel and Control Bar are copied,
  in the texture's own premultiplied byte order, with no per-pixel conversion.
  Switching modules and the bar's own refresh redraw only the buttons and tabs that changed.
  A Control Bar across the window is drawn by a small page of its own, so the panel's page
  stays the panel's width (the page's width set most of the scrolling cost).
  Resizing the panel or the Control Bar reflows the page continuously while the grip is held, one
  layout at a time: the next is asked for once the last is on screen. Asking every 60 ms queued
  layouts faster than the software renderer draws them, so the edge lagged and the picture jumped.
  Between layouts the edge follows the hand with the page at its own scale (a SteamVR surface keeps
  its picture's proportions, so a stretched picture grew both ways); any new area is filled with
  the panel's background only for that moment. A Control Bar docked above the window stays on
  the window's curve while its end is dragged (it used to slide along a straight line and jump
  back on release); centred, it grows from both ends, and held at the window's right end, its
  width mark is at its left end. Curved surfaces change size along their curve.
A Control Bar docked above the window can be made at most as wide as the
  window.
- **Splash Screen:** the preview opens in the section, below the pickers, as wide as the section.
- **PC Frame Controls:** Text Size, Panel and Control Bar Gap, Control Bar Width, Reset Panel and
  the Control Bar detach/return button now change the headset's panel. The page follows changes
  made in the headset, shows running-app icons, previews Frame-only splash images, shows the
  Frame's time, and copies PC splash images only when asked. Its cards match the headset's.
- **PC networking:** the PC app now reuses one SSH connection to the Frame. It used to open a
  new connection every five seconds, each with a multicast name lookup (LLMNR/mDNS) on every
  link, including the Steam Frame Wireless Adapter's, and a key exchange on the headset.
  While the window is hidden in the tray the Frame is checked every 30 seconds and Dashboard
  widgets are not polled. The embedded Frame Controls page starts with Chromium's device
  discovery and background networking off.
- **Backup:** Frame Settings can save and restore the Frame's settings (Root/Backups on the
  Frame). PC Settings saves one zip with both the Frame's and the PC app's settings
  (Root/Backups on the PC) and restores from a chosen zip. Pairing tokens are never included;
  Frame restore first saves the Frame settings it replaces. PC restore needs an app
  restart and does not yet save the PC settings it replaces; combined restore is not
  atomic across devices.
- **Customization:** Passthrough color with a content-matching switch, and Chaperone style,
  color, opacity, activation distance, wall height and floor bounds. These are SteamVR's own
  settings and apply while SteamVR is running.
- **Customization:** every section is a collapsible card. Passthrough and Chaperone colors use
  a color picker (swatches, a hue strip and, for the Chaperone, a saturation and brightness
  field). Boundary Style is labelled and explained. The Center Marker switch is gone: SteamVR
  on the Frame ignores it.
- **Splash Screen:** a picker each for Logo and Background, with Preview, Save and Remove
  buttons, in place of the Splash Images dialog.
- **Buttons:** a floppy disk saves or applies, a trash can removes (a second tap confirms), an
  eye previews, everywhere in the panel.
- **Dock:** follows the Steam window when it is tilted. Dropping the panel beside the window's
  left or right edge docks it there, and dropping the detached Control Bar just above the
  window's left end, middle or right end docks the bar. NavBar Side puts the navigation bar on
  the left or right of the panel; Panel Gap and Control Bar Gap set the spacing.
- **Control Bar Width:** Settings can stretch a docked Control Bar across the whole top of the
  window, leaving room for more controls; the docked panel keeps its own width below it.
- **Dock when the Steam UI closes:** a docked panel, and a Control Bar docked to the window, are
  hidden when the window they dock to closes (a game, the streamed desktop) and come back docked
  when it opens again. A free bar stays. Pressing the FrameWork button while the panel is hidden
  this way, or opening it with no window on screen, stands the panel on the end of Steam's
  taskbar, as before. It used to stay where the window had been. (The streamed desktop and a
  streamed Steam are not OpenVR surfaces: while they show, only Steam's taskbar, its footer and
  SteamVR's system UI are, so there is no window to dock to.)
- **Dock follows resizing:** a docked panel and bar follow the Steam window every frame while it
  is resized. The panel's picture scales with the window while it changes, as Steam's own does,
  and its page is laid out again once the window holds still for a quarter second: each new
  layout needs new textures, and handing those to SteamVR stalled the helper (once for 658 ms),
  leaving the panel and bar behind the window. A docked panel is now always in proportion to the
  window (it no longer stops at a 0.22 m minimum width on a small window), so its page keeps the
  same pixel size at every window size, as the bar's does: a window resize lays nothing out
  again and needs no new textures. Steps that take long enough to hold up following are logged
  as "Slow step". Steam reports no size change for its window (only its centre moves), so the
  helper checks the rendered edge itself each frame (four rays, about 40 µs) and measures the
  window again when it has moved. The panel used to be carried along as if the window had only
  moved, so a growing window covered it and a shrinking one left it in the air.
- **Docked Control Bar width:** any bar docked above the window is drawn by its own page, which
  may be as wide as the window (up to 8192 pixels; it was capped near 1 m by the panel page's
  width). Dragged out to the window's full width, the bar keeps the window's width as the window
  grows or shrinks (within 3 cm of the end counts; a docked width saved at the old 1.40 m limit
  counts too); taken off the window it keeps the width it has. Its width handle is on the bar's
  free end (the panel no longer shows a second one at its top right). While the window is resized the bar takes its new width every frame, showing its
  last picture on a canvas until its page has drawn itself at that width (the page now reports
  the width it drew at; before, a resize could leave the bar's old picture up for 2 s).
- **Docking with a detached bar:** the panel no longer shows its header just under the bar for a
  moment after docking; the page reports its new layout before the next frame is shown.
- **Navigation rail:** a second tap on the open module's tab collapses the panel to the rail.
  Hidden with the FrameWork button and shown again, the panel comes back as it was left:
  collapsed to the rail, or open on Apps. The choice is kept across restarts.
- **Closed module:** with only the navigation rail showing, the panel's move grip sits on top of
  the rail and the resize corner is hidden; neither floats over empty space any more.
- **PC Streaming card:** the streaming button opens a card in the Control Bar with Steam's link
  icons, a card per link (quality, packet loss, ping) and the host with Stop Streaming (two
  taps). Without a stream it lists the PCs that can stream VR, each with Start Streaming, which
  starts SteamVR on that PC with no game, as Steam's own "Stream VR From" does. The computer
  icon follows the theme. The streaming button shows the same bar as every other Control Bar
  item while streaming or while its card is open, and a glowing pip per active link in its
  corner: one (blue) on a single link, two (purple) on Multi-Link. The Multi-Link glow is gone.
- **First open:** the native panel helper is started ahead of the first press and kept running,
  so the panel opens at once every time.
- **Detached Control Bar:** the bar has textures of its own. It shared the panel's, which
  SteamVR does not draw on a second surface. Settings has a Return Control Bar button.
- **Control Bar:** a volume button with a slider and mute. Its speaker shows the level: a slash
  when muted, a dot up to 25%, then one more (larger) wave for each further quarter. The volume
  changes as the slider moves, not only when it is released; the Wi-Fi icon shows signal
  strength; a plug with a bolt (charging) or a check mark (plugged in, not charging) beside the
  battery. Settings has a switch for every Control Bar item beside the module switches, and
  Hide Migrated System Tools also hides Steam's own battery, Wi-Fi and volume icons for the
  items the bar shows.
- **Microphone:** the volume card has a second row for the default microphone, with its own
  slider (live while dragging) and mute; the microphone icon shows a slash when muted.
- **Notifications:** a bell at the bar's right end, with a count of unread notifications. Its
  card lists Steam's notifications (newest first, five then Show All). Every notification has
  the same two buttons: an eye opens it (the page Steam's own list opens, such as the wishlist,
  pending friend requests or trade offers, marking it read) and X dismisses it (two taps). Mark
  All Read clears the list. Opening the card marks the list viewed, as Steam's own tab does.
  Notifications is a Control Bar item in Settings, and Hide Migrated System Tools hides
  Steam's own bell when the bar shows it.
- **One card at a time:** opening the volume, notifications or streaming card closes the one
  that was open.
- **Battery tab:** the battery stands in a small tab on the bar's top-right corner, so it stays
  in place however the bar is sized or wraps.
- **Clock tab:** the time stands in a matching tab on the bar's top-left corner, in Steam's own
  clock format (12 or 24 hours) and the theme's gradient. Clock is a Control Bar item in
  Settings, and Hide Migrated System Tools hides Steam's taskbar clock when the bar shows it.
- **Sizes in Settings > Interface:** Icon Size, Text Size, Clock Size and Battery Size are all
  S/M/L buttons together in the Interface section. Text Size replaces the old step-by-step
  smaller/larger buttons with three set sizes (Medium is the default); Battery Size scales the
  battery tab to match the clock tab's heights.
- **Apply System-Wide reaches more of Steam:** SteamVR's window move handle and resize corner
  take the accent with a glow when pointed at, like FrameWork's handles; the icons of the window
  buttons (keyboard, theater, float, more options), Steam's side menu (icons and labels) and the
  taskbar's Steam and + buttons follow the theme. Steam's own backgrounds are left as they are.
- **Smooth resizing:** while the detached panel or Control Bar is resized, its edge follows the
  controller every frame (top-left corner fixed) and shows the matching part of a larger canvas
  holding the page at its current scale, so nothing stretches or steps while the page catches
  up; it returns to an exact texture once the page is drawn for the final size. The bar's and
  panel's sizes come from the page's own pixels, so resizing one no longer moves the other. A
  curved Control Bar keeps the same bend as it is made narrower or wider, instead of curling at
  narrow widths. The bar's end handle is two upright lines (||), drawn like the panel's corner.
- **Empty Quick Access area:** when the clock and every icon in Steam's Quick Access button on
  the taskbar are carried by the Control Bar, that empty area is hidden too. It returns when any
  of them is switched off on the bar, or when Hide Migrated System Tools is turned off.
- **Detached Control Bar width:** hold and move the detached bar's right end to make it wider or
  narrower than the panel; the bar follows smoothly and the width is remembered. Settings'
  Control Bar Width (Panel or Window) replaces a dragged width.
- **Detaching again:** a Control Bar returned to the panel goes back where it was (and docked
  where it was docked) when detached again, in the same session or after reopening the panel.
- **Cooling:** named fan profiles that can be saved, chosen and removed; dotted guides on the
  curve at each temperature point; the temperature and PWM line under the picker is gone.
- **Diagnostics and Tweaks:** every section is a collapsible card. Devices shows the battery
  meter and power marks in place of "Plugged in" and "Charging".
- **Apps:** less space between app tiles.
- **Theme:** the native panel's move and resize marks follow the selected theme.
- Updates remain separate for the Frame and the PC Companion (since v1.0.19): each has its own
  banner, button and dialog.

## v1.0.21: Dock fix, detachable Control Bar, PC Dashboard rebuild

- **Dock:** the docked panel no longer flickers onto the Steam window. The per-frame follow
  path inverted Steam's scaled transform as if it were unscaled, pulling the measured edge
  toward Steam's centre every frame. The docked panel is curved along Steam's arc again.
- **Dock targets:** when Steam's active frame is not a Steam page (PC Desktop and other
  streamed or desktop frames), Dock uses the largest window-like surface on screen. The
  service log records each dock target and the surfaces that were visible.
- **Native panel by default:** the installer builds the native OpenVR panel whenever the
  Frame has the build dependencies; `FRAMEWORK_NATIVE_OVERLAY=skip` keeps the fallback.
- **Module X:** closing a module leaves only the Control Bar and the navigation rail.
- **Control Bar:** a new pop-out button detaches the bar onto its own surface, which can be
  moved independently with its grip and returned with the same button. Its place is saved.
- **PC Streaming icon:** a line under the icon on a single link, a glow on Multi-Link, both
  in theme colors.
- **Settings (Frame and Frame Controls):** one divider under the header; "Hide Migrated System
  Tools"; a Directories section with only the Root directory, shown on the desktop too.
- **Splash images:** kept in `Root/Splash_Images` again on both devices; the installers move
  PNGs left in the root by v1.0.18–1.0.20. Frame Controls on the PC copies new PNGs from the
  PC's Splash_Images folder to the Frame when Splash Images is opened and previews them locally.
- **PC app cards:** Dashboard, Utilities and Settings cards sit on a twelve-column grid. A
  dragged card shows an outlined landing box, pushes other cards out of the way, and can be
  resized up to the full window width. Move grips sit on the top edge; card content stays at
  the top. Layouts persist (older saved layouts start from the default arrangement).
- **PC Dashboard widgets:** each widget shows a headline reading, labelled readings with
  meters, and direct actions (Cooling profiles, Bluetooth, Capture Protection, clipboard).
- **PC Settings:** Content Folders is now Directories; the Frame address caption is removed.

## v1.0.20: Private release metadata fix

- Release manifest checks use authenticated Git, matching the installer. This
  works for a private GitHub repository, where anonymous raw-file requests may
  return 404. If a manifest cannot be verified, the app withholds the offer.

## v1.0.19: Separate update flows

- Frame and PC companion updates have separate banners, dismiss actions,
  Settings buttons, and guided dialogs. Each dialog shows its own step progress.
- PC updates stage files while the running app stays open. The dialog then says
  an Application Restart is required and offers a Restart Application button.
  Restarting is scheduled through the user systemd manager so it completes after
  the current window exits.
- Each GitHub release includes `release.json` with separate Frame and PC version
  numbers. Future updates can change one application without prompting to update
  the other. If that manifest cannot be verified, the app withholds an update
  offer rather than guessing which application needs it.

## v1.0.18: Dashboard layout and stable Frame fallback

- Dashboard widgets now show live summaries for the selected PC and Frame modules.
  Dashboard, Utilities, and Settings cards can be resized and placed above,
  below, left, or right of other cards. Placement previews and layouts persist.
- Frame and PC content roots derive Transfer, Logs, Boot_Videos, and Splash
  Images locations together. Splash PNGs use the root folder; valid new images
  appear in Customization without a reboot. PNG content is checked before Set.
- The shared Frame UI calls quick controls the Control Bar. Its Dock control is
  left of Wi-Fi, battery and percentage use the current theme on the right, and
  the collapse chevron is gone. A module X closes its content while the Control
  Bar and navigation remain; the puzzle-piece button hides the whole panel.
  Control Bar actions no longer wait through a fixed 2.5-second delay.
- File browser loading and path status sits beside the trash icon on both sides.
- The native OpenVR panel remains a headset acceptance gate after a visibility
  regression in v1.0.17. This release installs the working Steam dashboard
  fallback by default, with Dock shown unavailable there. An updated native
  renderer can be built with `FRAMEWORK_NATIVE_OVERLAY=build` for controlled
  testing after the headset is ready.

## v1.0.17: Dashboard and themed controls

- Desktop Overview is now Dashboard. Add Widget offers Frame controls and useful
  PC tools; cards can be added, removed, collapsed, resized, and reordered.
- Desktop Settings has independent PC and Frame paths for Transfer, Logs,
  Boot Videos, and Splash Images. The Frame saves all four paths together.
  Capture Protection remains in Tweaks and is no longer repeated in Settings.
- The PC file browser can move up from Transfer to its FrameWork parent and
  open sibling folders without changing the configured transfer destination.
- Theme colors now cover app tile borders, input fields, choices, dropdowns,
  startup video controls, helper text, and the embedded Frame page background.
  The PC folder picker also styles its listing and toolbar. Scrollbar arrow
  buttons are hidden, Clipboard actions are compact, and Frame Controls Refresh
  stays visible at the minimum window width.

## v1.0.16: Centered card header grip

- Card move bars stay centered on cards with and without header actions while
  titles and actions remain on the same compact row.

## v1.0.15: Content folders and first install

- Card titles, move bars, and header actions now share one row, reducing unused
  vertical space. Utilities Diagnostics can open the local Logs folder directly.
- Both installers create `~/Documents/FrameWork` with `Transfer`, `Logs`,
  `Boot_Videos`, and `Splash_Images`. Settings can change the PC and Frame roots
  together; the Frame updates its custom video, splash, and transfer sources in
  one validated operation. Diagnostic ZIPs save to the PC Logs folder.
- The guided first Frame installation now fetches the latest numbered GitHub
  release before checking and installing it, including when only the desktop
  companion was installed. It also pairs the PC service after installation.
  Update checks still address Frame and PC separately.

## v1.0.14

- Desktop Utilities uses themed icons for refresh, folder navigation, browsing,
  new folder, and delete actions. Settings groups Frame Connection,
  Compatibility, and Capture Protection with a dedicated conflict details area
  and a slider matching the Frame controls. Capture Protection changes refresh
  across both surfaces. The Frame Controls tab uses title capitalization.
- Desktop card headings are left aligned, with Overview's Refresh and Restart
  actions on the same row as their headings. Frame Controls has a Refresh button
  in the navigation row. Settings uses a shorter Install FrameWork label and
  buttons sized to their text; the PC Companion subtitle sits closer to the title.
- Frame module titles now share the Apps divider; Fan Control is labeled Cooling.
  Customization, Settings, and Tweaks use clearer section dividers and title
  capitalization. Theme controls, diagnostics timestamps, and status copy have
  been simplified. Icon size choices show themed S, M, and L octagons; Settings
  and Apps icons follow the same themed octagon styling. Tweaks remembers the
  Frame's SteamVR settings across restarts and shows the saved toggle states
  when SteamVR cannot be read. Desktop Overview resize grips sit at card corners.
- Utilities now accepts PC and Frame transfer folders directly above their file
  browsers. Enter or Go applies a path; the PC Browse button applies a selected
  folder. The transfer settings card and redundant helper copy are removed from
  desktop Settings. Overview cards now keep independent widths and heights and
  wrap as the window narrows. The shared Frame and desktop Apps page has one
  aligned Apps header, separators around the app tiles, and a persisted Small,
  Medium, or Large icon setting. Smaller icons allow more tiles per row.
- Desktop Overview now has two resizable cards that can be reordered with their
  top grips; a placement marker shows the destination. Headings are centered
  above a divider, actions are in the card headers, and redundant helper text
  and the PC Games card are removed. Panel borders and corners have more room.
  The Frame Controls WebEngine surface is activated while the window is hidden
  so its first visible tab switch does not remap the Wayland window.
- Frame Connection now opens a guided Frame installer. It runs at desktop window
  startup if the Frame service is absent or unhealthy, checks passwordless SSH,
  session, native dependencies and the package preflight, and requires Developer
  Mode confirmation before installation. Each desktop window launch and the
  Settings check compare GitHub tags with the installed Frame and PC versions
  separately. A dismissible banner names only the applicable target(s); the
  guided flow updates Frame then PC when both are behind. Overview resize grips
  now match the Frame panel's two diagonal corner strokes.
- Compatibility diagnostics now identify active Framey/Frame Fan services and
  unknown fan-service overrides. Custom Cooling changes are blocked when fan
  ownership is uncertain; the root Cooling wrapper falls back to stock mode on
  a detected fan conflict. The Framey service and user files were already absent
  in the November 10 Frame inventory. The new root wrapper needs a sudo-authenticated
  reinstall on the Frame before this fallback is active there. Desktop dialogs, file pickers and menus
  now share the active Frame theme.
- New CachyOS/Linux PC companion window and KDE tray icon use the FrameWork icon.
  Its icon colors follow the active Frame palette in the window, tray and launcher.
  The window follows the Frame's active theme, shows capture and SteamVR status,
  and keeps the confirmed Steam + SteamVR repair action. Frame controls now load
  inside the main window, and the redundant VR Link tab is replaced by Utilities.
  Utilities manually transfers text clipboard content, browses PC and Frame
  transfer folders side by side, transfers selected regular files and ZIPs over
  SSH with arrows between the panes, creates folders, deletes selected content
  after confirmation, and pulls Frame and PC logs into a ZIP. Transfer folders
  are configurable from either device. The header shows live Frame connection
  and an exact battery percentage beside a four-section diagonal meter, matching
  the Frame Control Strip. Frame controls preload while the desktop window is
  hidden, avoiding a Wayland hide/show transition when that tab opens.
  Cards in Overview, Utilities and Settings use centered bar grips and show a
  placement marker while moving. The desktop navigation has rounded
  theme-colored borders; the extra header labels were removed. Changes made on the
  Frame sync within about five seconds; changes made through Frame controls apply
  to the desktop theme and icon immediately. Custom boot videos can be copied into
  a local preview cache on demand. Closing the window releases Qt WebEngine
  memory as the tray service restarts.
- The attached native panel now follows Steam dashboard pose changes each event
  frame while dragging. It measures the rendered edge and curvature again after
  motion settles or the dashboard size changes, avoiding repeated expensive
  surface scans during movement. Headset movement acceptance remains to be repeated.
- Custom boot video imports now accept WebM clips up to two minutes. The existing
  80 MB and 1920 × 1200 limits remain in place.
- Customization adds Nature, Ocean, Moonlight and HEV themes. Custom theme and boot
  video controls now sit at the right end of their action rows. Video preview shows
  its resolution and warns when Steam may crop an unusual aspect ratio.
- Splash Images can install or restore 2048 × 2048 PNG background and logo overrides
  from a chosen folder. SteamOS processes these during boot, so changes may appear
  on the following boot. FrameWork preserves a pre-existing user override for restore.
- The native Qt panel now starts when first opened and exits after 90 seconds closed,
  reducing boot-time work and idle memory use. A cold first panel open may take longer.
- The November 9 long pre-video startup coincided with Steam installing a pending
  client update for about 24 seconds; the boot log does not implicate video playback.

- New Devices tab for Bluetooth, built on Steam's own Bluetooth manager. It lists
  paired devices with their type, connection state and battery level (highlighted
  at 20% or lower), connects, disconnects and forgets them (Forget asks first),
  and turns Bluetooth on or off. Search for devices finds nearby ones to pair;
  the search stops when you leave the tab or after 60 seconds, and never cancels
  a search Steam's own Bluetooth page started. Pairing codes are confirmed in
  Steam's own prompt.
  - VR & controllers lists the headset, each controller (left/right), full-body
    trackers and base stations from SteamVR, with connection, battery and charging,
    and any other Steam Input controller. Devices SteamVR sees only on the PC, such
    as trackers plugged into it, are included and marked "On PC" (needs the updated
    PC companion). Each device appears once, even when several sources report it.
  - bHaptics wearables (TactSuit vests, Tactosy sleeves, hands and feet, Tactal and
    TactVisor, TactGlove) are recognised in the Bluetooth list with their own icons,
    type and side.
  - Search finds each nearby device once (devices that rotate their address are
    grouped by name, strongest signal first) and drops devices no longer heard.
  - Bluetooth power is a switch with search as a magnifier button beside it.
- All on/off options across FrameWork are slider switches instead of checkboxes.
- New Control Strip: a separate card above the FrameWork panel, which makes room
  for it below. It shows connection health (tap for Diagnostics) and the Frame's
  battery, then octagon icon buttons for Wi-Fi, Bluetooth, airplane mode, Room View,
  the Playspace menu and the PC streaming menu. A lit button is on. Turning Wi-Fi
  off or airplane mode on asks for a second tap, since either stops PC streaming.
  A Fix PC Desktop button appears only when the PC Desktop capture is stuck. It
  collapses to a slim bar with health and battery, and can be turned off in
  Settings, giving the space back to the panel.
- Room View, Playspace and Streaming are moved out of the SteamVR tray into the
  Control Strip, which presses SteamVR's own buttons, so their menus open where
  they always did. The tray buttons come back whenever the Control Strip is off,
  and a Settings switch keeps them in the tray.
- The idle Streaming Status button remains consolidated after a streamed game
  exits, including when SteamVR reuses and restyles its taskbar button.
- New Customization tab with a painter's palette icon. Classic, Ember, Mint and
  High Contrast themes preview live and apply to FrameWork's panel and taskbar
  control; the theme buttons are Apply and Cancel. Create, name, edit, save and
  delete up to 20 custom themes through one Custom Themes dialog. Choose colors
  with swatches and sliders; no hex entry is needed. Saved palettes persist
  across restarts and can be previewed before applying. A compact dropdown lists
  installed startup clips, shows which one Steam plays now, and previews them in
  the panel; preview keeps playing through background refreshes. WebM files in
  a saved folder on the Frame are listed in the Custom Boot Videos dialog for
  one-click import and preview. The folder defaults to `~/Videos` and can be changed
  in the dialog. Custom WebM files
  (up to 2 minutes, 80 MB, 1920 × 1200) import to the Frame's verified Steam
  movie folder and can be removed again; removing the selected clip switches
  Steam back to its default first. A discovered custom clip can be selected for
  startup through Steam's setting, with readback and rollback on failure. The
  firmware splash and Steam Points Shop movie picker remain with Steam.
- Startup movies you own from the Steam Points Shop are listed under **Owned on Steam**.
  **Download and Preview** has Steam download the clip into its own cache and opens a
  local preview without changing the startup choice. **Set** selects the downloaded
  clip. **Remove download**
  frees the space (switching to Steam default first if it was selected). The Frame's
  dashboard has no screen for this, but Steam's client supports it.
- **Apply System-Wide** (opt-in, under Customization → Themes) carries the applied
  theme into Steam's and SteamVR's own UI: dashboard, taskbar, menus, footer,
  tooltips, keyboard, volume, notifications, SteamVR settings and window controls.
  Steam's blues take the theme accent and its blue-grey surfaces take the theme
  background. Text, warnings and status colors keep their contrast and meaning.
  Turning it off, choosing Classic, or exiting FrameWork restores Steam's exact
  colors; nothing on disk is changed.
- Text fields open the SteamVR keyboard on pointer press and keep it open while
  the field is clicked again to move the caret or select text. The bridge clears
  the field when Steam reports empty text and preserves the unsaved name and caret
  through a form refresh.
- Tweaks lists running PC games that have a verified Steam game process group.
  Stop on PC asks for confirmation and signals only that game's group; SteamVR,
  Steam and VR Link stay running. Games without a verified group are not offered.
- The Frame's battery is the fuel gauge's measured charge everywhere, with what the
  power is really doing: Charging, Plugged in · not charging (full), or On battery.
  Steam and SteamVR report 100% whenever charging pauses near full, so Devices no
  longer disagrees with Diagnostics.
- Tweaks gains Streaming, Foveated streaming and Eye tracking sections. They change
  SteamVR's own settings on whichever device owns them, through SteamVR's settings
  interface, so they apply immediately as in SteamVR's settings pages:
  - On the PC (needs the PC companion): Multi-Link streaming (Wireless Adapter and
    Wi-Fi at once), the foveated area (more detail or more area, ±20°), sharpening
    before encoding and its strength, sharing eye tracking with PC apps, and eye
    and face tracking over OSC.
  - On the Frame: foveated sharpening, highlighting the foveated areas while
    tuning, eye tracking on or off, the dominant eye, and tracking it only.
  A setting whose device cannot answer stays visible, disabled, with the reason.
  Settings that only act on a PC stream (Multi-Link, the foveated area and
  sharpening, highlighting, eye-tracking sharing and OSC) keep their configured
  values but are greyed out until a PC stream is running; the Frame's own eye
  tracking, dominant eye and dominant-eye-only stay editable at all times. The
  service refuses those changes outside a stream too. When the PC is offline,
  Tweaks shows the PC's last-read settings, read-only, with when they were read.
  The desktop VR Link page follows the same rule, using the Frame's stream state.
- Customization dialogs (Custom Themes, Custom Boot Videos, Splash Images and video
  preview) close from an icon beside their title instead of a separate Close row.
  Folder fields share one row with Save and a refresh icon, New theme is a card
  beside the saved themes, and the color picker's Done sits in its header.
- The PC Desktop repair lives on the Tweaks page only; other pages no longer show
  the stuck-capture banner. The Tweaks icon still gets its alert ring.
- Diagnostics merges Connection, PC Streaming and the new Connection Health into one
  Connection card, grouped top to bottom: overall health, PC Streaming links (state,
  quality, loss and ping per link), the Frame's Wi-Fi, FrameWork's Steam bridges,
  then recent events. Duplicate rows are gone. Health shows whether PC streaming is
  running well or with issues, what is wrong right now, and a timeline
  of stream, Wi-Fi and PC events (link drops, quality changes, packet loss and
  ping spikes, weak signal, access point roams and band changes, Steam and PC
  Desktop capture problems). Each warning lists events from other sources within
  15 seconds as "nearby", which are not necessarily the cause. Thresholds have
  hysteresis so borderline readings don't flap. The history stays on the Frame,
  is kept for 24 hours (up to 300 events) and can be cleared. Access point
  addresses are never stored.

# FrameWork v1.0.13 (stable): curved attachment and resize handle clearance

- Attached panels now continue the selected window's rendered curve. FrameWork
  measures the cylinder SteamVR draws the window on and sits on the same arc
  with the same curvature, so it no longer looks tilted as the Dashboard grows.
- Top and bottom now follow the window's rendered edges, not SteamVR's nominal
  flat transform or the floating footer below the window.
- Windows that render flat keep the flat, edge-facing placement.
- Increased the gap beside the rendered window edge to 30 mm so FrameWork clears
  Steam's resize handle.
- The taskbar puzzle piece now shows the blue/purple gradient while toggled on.
- Unlocked layouts show a pencil on every app tile to change its name and icon.
- Custom app icons can be chosen when adding or editing an app, from installed
  icons or images in Pictures, Downloads, Desktop or Documents (or a typed path).
  The chosen image is copied into FrameWork's settings folder.
- Switching to an app that is already open from a FrameWork folder (such as the
  KDE desktop) now finds its window reliably.
- New Tweaks tab. With the optional FrameWork PC companion (`pc/install-pc.sh`)
  on a Linux streaming PC, it detects when Steam's PC Desktop capture gets stuck
  (black PC Desktop after a quick capture restart), offers a confirmed one-tap
  repair on the PC, and can keep SteamVR Status from taking focus, the most
  common trigger. The repair closes Steam, its runtime and SteamVR completely
  (other running games are left alone), relaunches Steam with its original
  flags, confirms it is up, then starts SteamVR so the Frame can reconnect.
- The PC companion stops KDE from asking which screen to share on every Steam
  start. KDE ties Steam's remembered choice to how Steam was launched (menu or
  autostart versus a terminal or service); the companion keeps the choice Steam
  saved valid for both, and the repair relaunches Steam the way KDE does.

# FrameWork v1.0.12 (stable): rendered-edge attachment

- Attached panels now locate the visible right edge of the selected SteamVR
  window by intersecting its rendered surface. The reported flat transform
  placed FrameWork far beyond small windows and inside large curved windows.
- The panel follows that edge as the Dashboard changes size. Its rotation follows
  the curve gently, so the right side stays visible without turning sideways.

# FrameWork v1.0.11 (stable): active-window fit and live streaming diagnostics

- Attached FrameWork follows the selected SteamVR frame, including Desktop and
  other app tabs with their own OpenVR surfaces. It uses the target's right edge,
  top, and bottom, and no longer rotates around SteamVR's curved surface.
- Reduced the attached side gap to 5 mm and aligned the Steam Dashboard's panel
  bottom with its floating footer when available. Rounded corners remain.
- Diagnostics reads both streaming connection paths directly from SteamVR's live
  status, without opening the details popup. Connection shows Wireless Adapter
  and Wi-Fi Connection status; PC Streaming shows their Quality, Packet Loss, and
  Ping. Removed the redundant Link row.
- System disk and user disk free space now appear on separate rows.

# FrameWork v1.0.10 (stable): retain recent Steam streaming readings

- FrameWork samples Steam's expanded PC streaming indicator while it is visible,
  even before Diagnostics opens. If Steam closes the details popup when the panel
  opens, Diagnostics shows the last observation with its age for up to 30 seconds.

# FrameWork v1.0.9 (stable): Steam streaming diagnostics and panel fit

- Diagnostics reads the Quality, Packet Loss, and Ping values displayed in Steam's
  expanded PC streaming indicator. Multi-Link connections remain separate: the
  Wireless Adapter and Wi-Fi connection each show their own readings. Samples are
  labeled live while the indicator is open; the last observation remains visible
  for at most 30 seconds with its age, then becomes unavailable.
- GPU load now reads the Frame's MSM DRM render-node load when available. User storage
  now measures the home filesystem rather than the small SteamOS root partition.
  Battery, CPU, memory, Wi-Fi, fan, and temperature values retain their named sources.
- The docked panel fits the Dashboard's changing visible height between its top and
  bottom bar, including the corresponding width and right edge. The panel uses
  transparent rounded corners to match the Steam Dashboard style.

# FrameWork v1.0.8 (stable): optional Apps and Diagnostics

- Folder bars now show their total item count at the right edge.
- Settings now includes an Apps module switch. Disabling it hides the Apps page
  and restores original taskbar icons while keeping the FrameWork entry and
  Settings available to turn Apps back on.
- Added a heartbeat Diagnostics tab with read-only System Status and Connection
  cards. Readings come from the Frame's local power, CPU, memory, storage, fan,
  thermal, route, and Wi-Fi sources. Steam UI bridge status is shown separately;
  unverified PCVR stream metrics are marked unavailable.
- Diagnostics polls only while its page is open. The page and scroll position
  remain in place as values refresh.

# FrameWork v1.0.7 (stable): Settings, Apps picker, Cooling, and attached-panel refinements

- Moved Ignored Apps to a collapsible card at the bottom of Settings, with
  Restore buttons sized to fit their labels.
- Matched the Add App ignore control to its row height. Ignoring an app keeps
  the picker open, preserves its scroll position, and does not close the native panel.
- Cooling sensor polling updates only its live readouts, leaving the curve
  editor and scroll position in place.
- The attached panel follows changes to the Steam Dashboard's height and
  orientation, while its vertical frame remains upright.

# FrameWork v1.0.6 (stable): Full Cooling, Apps discovery, and panel spacing

- Added a Full Cooling preset that commands the Frame fan's maximum PWM value,
  98, at every temperature. Custom curve output now displays as a percentage
  of that maximum, with the existing charging and hot-temperature floors kept.
  Existing 30–55 Custom curves migrate to safe high-temperature points.
- Added Computer Streaming's Desktop and Steam tabs to Apps discovery while
  preserving their original Steam click behavior.
- The Add App dropdown has a small ignore control beside each item. Settings
  lists ignored apps and lets them be restored. Removed the bar-icon capture
  button from Add App.
- Reduced the native move-grip/header and Settings/resize clearances to
  approximately 16 px each.
- The root installer now waits through an initial stale controller status
  without printing a Python traceback before its successful health check.

# FrameWork v1.0.5 (stable): grip clearance and Cooling profiles

- Fixed the native panel stylesheet cascade that let the later UI stylesheet
  erase the move grip and resize corner clearances. Header controls now start
  below the move grip; the Settings tab clears the resize corner.
- Added Stock, Quiet, Balanced, Performance, and Custom Cooling profiles. A
  compact in-panel picker and five-point editor display the resulting curve.
- Added a root-owned controller wrapper with one fan writer at a time. It runs
  Valve's stock controller for Stock mode and falls back to it on bad config,
  missing/invalid sensor data, fan alarm, or PWM readback failure. Custom curves
  cannot reduce the hot-temperature or charging safety floors.
- Added an optional root installer and `--restore-stock` command. Controller
  code lives under SteamOS's writable `/var/lib` partition. The normal
  FrameWork installer remains user-level.
- Frame check: Qt WebEngine measured 48 px between move grip and header, and
  56 px between Settings and resize. A timed Balanced profile set PWM 33 and
  tach changed from 8523 to 7091 raw; a timed Custom curve set PWM 37 and tach
  changed from 6632 to 7816 raw. Both tests reported no fan alarm and returned
  to Stock. Actual reboot behavior still needs a headset test.

# FrameWork v1.0.4 (stable): optional Cooling readout

- Added a fan icon and **Cooling** tab to the right rail. Its **Fan Control**
  page shows live fan speed, PWM output, fan alarm, sampled temperature, and
  stock controller status using theme colors.
- Added a Cooling toggle under Settings > Modules. It is enabled on existing
  layouts and can be hidden without changing fan control.
- Registered Cooling as a built-in read-only module. The page polls only while
  it is visible; Valve's stock fan service remains in control.
- The command-line probe now distinguishes raw tachometer counts from the
  stock-scaled RPM estimate shown in Cooling.
- Documented the first active hardware test. PWM 55 coincided with a rise in
  tachometer reading; PWM 45 read back as 46 and did not change tachometer
  during the observed four seconds. Stock cooling was active after the test.

# FrameWork v1.0.3 (stable): grip clearance and read-only fan probe

- Increased native panel clearance below the move grip and above the resize corner.
- Added `frameworkctl.py fan-probe` to report controller ownership, fan RPM/PWM,
  and named CPU/GPU temperatures. It reads sensors only and fails its baseline
  check if stock cooling is inactive or a Frame Fan override remains.

# FrameWork v1.0.2 (stable): drag previews and interface sounds

- Removed the puzzle mark from the panel header. The native header now clears the
  top move grip, and the Settings rail tab clears the bottom resize corner.
- Unlocked folders drag from the name bar. Tap still expands or collapses them.
- Dragging shows insertion lines for app and folder ordering, highlights folder
  destinations, and displays a destination label before release.
- Subtle click, tab, and open/close cues use the browser audio engine. The new
  **Interface Sounds** setting persists and is on by default for existing layouts.

# FrameWork v1.0.1 (stable): Apps rail and drag removal fixes

- The Apps grid tab starts the right rail. Settings sits at its bottom, and the
  puzzle mark in the header remains the application logo.
- The + app picker starts at **Select App...** and requires an explicit choice.
- Folder rename and removal live in the unlocked folder gear. Settings no longer
  contains folder actions. Folder removal asks for confirmation.
- App and folder drags now keep the trash visible through drop hit testing. Both
  light the trash on hover; removing assignments restores original icons.
- The native resize corner keeps its diagonal mark and uses the theme accent on hover.

# FrameWork v1.0: folder layout and removal controls

- Unlocked folders show a rename gear and a left drag handle. Folder order is saved.
- App tiles can be dropped on a trash control at the bottom of the panel to remove
  their assignment; consolidated Dashboard icons return when available.
- The + page now creates apps or folders, with compact app and destination pickers.
  Folder creation is no longer in Settings.
- Settings no longer shows the long move/resize instructions. The text control reads
  **Text Size**. This source release awaits headset acceptance for the new interactions.

# FrameWork v0.1.0-dev15: panel polish

- The bar puzzle piece is grey while closed and glows purple while open. The header uses
  a bracket to mark the active page; the dock and layout lock light up only when active.
- The Add app picker is a compact in-panel dropdown. Settings uses shorter folder actions,
  a single-row text size control, Reset Panel, and a confirmed Exit FrameWork action.
- The default native text zoom is 0.81 (two 0.9 steps smaller); old saved default zooms
  migrate to it. Scrollbars use theme tokens for blue and purple styling.
- Attached resize now recalculates the docked pose as width changes, keeping the panel
  anchored to Steam's edge throughout the drag.

# FrameWork v0.1.0-dev14: fourteenth hardware attempt

### Changes after the thirteenth Frame test

- **Attach no longer tucks the panel behind the dashboard.** SteamVR draws the dashboard
  window curved around the wearer (while reporting curvature 0), so its right edge sits
  ~9 cm in front of the window's flat plane and turned ~24° toward the wearer. FrameWork now
  measures the real surface by ray-casting it near the right edge
  (`ComputeOverlayIntersection`), derives the curve, and places the panel along the same
  circle 2 cm past the true edge, facing the wearer like the window does. Measured on the
  Frame: 2.1 cm gap at the same depth as Steam's edge, identical top and bottom.
- This also fixes the height looking wrong when attached: the panel was further away than
  the window's edge, so it looked shorter even when its height matched. It still re-reads the
  window every 250 ms and follows moves and resizes.
- **Header:** the "FrameWork" title is replaced by the FrameWork mark (the puzzle piece in an
  octagon) in the top-left corner. Sub-pages keep a short title (Settings, Add app,
  Customize app).

# FrameWork v0.1.0-dev13: thirteenth hardware attempt

### Changes after the twelfth Frame test

- **Clicks work again.** dev12 drew the panel into part of a larger texture; SteamVR maps
  laser hits over the whole texture, so every click landed in the wrong place. The texture
  now always matches the page exactly (mouse scale = page size). On a size change new images
  are made and the old pair is released two seconds later; re-layout while the corner is
  dragged is limited to every 150 ms.
- **Resize and move as before.** The edge handles are gone. The corner resizes freely in both
  directions when the panel is free, and only the width while attached (its height follows
  the Steam window). The top bar moves it.
- **Attach is a header button.** **|←** beside the lock attaches/detaches; it is lit while
  attached. The settings checkbox is removed.
- **Faster first open.** The native panel now starts as soon as Steam's bar is attached
  instead of on the first press, so the first press after an update or reboot no longer
  waits for Qt WebEngine. The service log records how long each press took.

# FrameWork v0.1.0-dev12: twelfth hardware attempt

### Changes after the eleventh Frame test

- **Attach to the Steam window.** Settings → *Attach to the right side of the Steam window*.
  The native panel reads the corners of Steam's dashboard window from SteamVR
  (`GetTransformForOverlayCoordinates` on `valve.steam.gamepadui.main`) and docks 2 cm to
  its right, in the same plane, top-aligned and as tall as it. Every 250 ms while open it
  re-reads them, so moving or resizing the Steam window moves and resizes the panel. Its
  width is kept as a proportion of the height and it renders at Steam's text scale (720 CSS
  px tall), so it scales together with Steam. Moving it with the top bar detaches it.
- **Independent width and height.** New right-edge and bottom-edge handles; the corner now
  resizes both directions independently instead of keeping the shape. Free-standing panels
  keep a constant pixel density, so resizing adds room instead of stretching content.
  *Smaller*/*Larger* change the panel size and new *Text smaller*/*Text larger* change
  the content scale. Older saved placements (width only) still load.
- The texture is allocated once at 1200×1200 and the panel uses its top-left region
  (`SetOverlayTextureBounds`), so resizing never reallocates images SteamVR may be reading.

# FrameWork v0.1.0-dev11: eleventh hardware attempt

### Changes after the tenth Frame test

- **Settings persist across updates and restarts.** Consolidation was being switched off
  and saved whenever the service started or Steam's pages disconnected (every update).
  The saved choice is now never changed by FrameWork; while no menu is reachable the bar
  simply shows originals, and hiding resumes when the menu returns.
- **SteamOS system keyboard.** The FrameWork-drawn keyboard is removed. Tapping a text
  field asks SteamVR to show its keyboard for the panel (`ShowKeyboardForOverlay`); typed
  text is applied to the field as it changes and on Done.
- **No duplicate launches.** Tapping an open program brings its window forward through
  Steam's frame focus action instead of launching. Taps while a program is still starting
  (30 s) do not launch again. A window that appears after a FrameWork launch belongs to
  that program even if its title does not name it.
- **Close from FrameWork.** Open programs show a × and a window count. Close runs the
  same "Close" action as Steam's taskbar item for each of the program's windows.

# FrameWork v0.1.0-dev10: tenth hardware attempt

### Changes after the ninth Frame test

- **Grouped apps no longer flash on the taskbar when launched.** The service now gives the
  bar the launch-menu program names, so the bar recognises a new program window itself
  (same title rule as the service: exactly one program must match). With consolidation on,
  a new window belonging to a grouped program is hidden inside the bar's MutationObserver
  callback, which runs before the browser paints, instead of after a 700 ms scan delay and
  a service round trip.
- Program icons are sent to the bar for every grouped program, so a window shown while
  consolidation is off gets its icon on first scan.

# FrameWork v0.1.0-dev9: ninth hardware attempt

### Changes after the eighth Frame test

- **Launch-menu programs persist.** FrameWork reads the same list Steam shows under
  **+ → Launch program** (`SteamClient.Apps.ScanForInstalledNonSteamApps`) from Steam's
  SharedJSContext page over the existing loopback CDP port, and launches entries with
  Steam's own `LaunchNonSteamApp` using the command line Steam returned. Tiles are keyed
  by the program's `.desktop` file, so they keep their icon and stay launchable after the
  app closes.
- **Running windows map to their program.** The bar reads each window's Steam tab title
  (e.g. "New Tab - Chromium") and matches it to exactly one program. Adding a running
  window saves the program; tapping a running program focuses its window instead of
  starting a second copy; consolidation hides the running window's bar icon even though
  its gamescope window number changes on every launch (the blank-slot report).
- Saved dev8 tiles for gamescope windows migrate to the matching program.
- Program icons share the native panel's icon budget, so the panel state stays under the
  pipe limit.

# FrameWork v0.1.0-dev8: eighth hardware attempt

### Changes after the seventh Frame test

- Move and resize marks now match Commander's cards: a centred bar grip at the top
  (grey, purple while pointed at or held) and the two-stripe bottom-right resize corner.
  Hit areas are larger than the marks for laser use. The four-arrow header icon is gone.
- A second press of the puzzle piece while the native panel was starting made the service
  also open the old in-dashboard panel inside Steam's main page. Presses during start-up
  are now ignored; the dashboard panel is used only if the native panel cannot run, and it
  is closed whenever the native panel answers.
- Steam dashboard squashed: on the Frame, Steam's main dashboard page was laid out at
  750×713 device pixels inside its 1920×1080 window (it measured 1280×720 CSS earlier the
  same session). It stayed that way with FrameWork stopped. FrameWork uses only
  `Runtime.evaluate`/`addBinding` and never resizes Steam windows; the trigger has not been
  identified. Restarting Steam/SteamVR restores the size. Report if it recurs.

# FrameWork v0.1.0-dev7: seventh hardware attempt

### Changes after the sixth Frame test

The sixth test confirmed the native panel appears and drag and drop works. It reported
three problems, addressed here:

- **Flashing on hover, click, and drag.** Captured frames were verified opaque on the
  Frame; the flash came from `SetOverlayRaw`, which replaces the overlay texture on each
  call so SteamVR briefly shows the scene behind. The helper now copies frames into two
  persistent Vulkan images and hands them to SteamVR with `SetOverlayTexture` (raw upload
  remains as a fallback). Frames with any transparency are never shown, and the page
  background is opaque.
- **Text fields did not accept the headset keyboard.** The offscreen panel cannot receive
  system keyboard input, so text fields now open a keyboard drawn inside the panel
  (letters, shift, numbers, symbols, backspace, clear, space, Done), clicked with the laser.
- **Panel too large, fixed in place.** Default width is 0.48 m at 0.85 m (was 0.90 m
  at 1.15 m). A move handle and a resize corner follow the controller while held;
  settings has Smaller/Larger/Reset. Size and gaze-relative position are saved to
  `~/.config/framework/native_panel.json` and restored on the next open.
- On the Frame (scripted, no headset): Vulkan texture path active, in-panel keyboard
  typed into the Add form and `add_member` received the name, size/reset buttons
  emitted placements, drag and hold still work, the helper exits cleanly.
  Controller-following move/resize needs real controllers and was not exercised.

# FrameWork v0.1.0-dev6: sixth hardware attempt

### Changes after the fifth Frame test

- The taskbar control has a transparent, borderless background while closed. Its
  current highlight appears while open or hovered.
- Header controls use blue/purple SVG artwork inside octagons, matching the base
  icon. App images sit inside matching octagonal frames.
- The global + opens one form to choose a running app, destination, and optional
  display name. Per-panel and per-folder Add buttons are removed.
- Unlocking the layout enables drag placement within a row, into a folder, or back
  into Panel apps. A long press selects a tile without launching it; its gear opens
  rename and remove actions. Arrow controls and member renaming in settings are gone.
- The fifth hardware test showed the previous Steam-page panel failed to appear over
  Desktop, games, and utilities. This build adds a standalone OpenVR overlay with
  an offscreen Qt WebEngine renderer. It uses the existing validated service actions
  through a private pipe and carries Steam thumbnails into the native panel.
- Review fixes before the sixth test:
  dropdowns were replaced with tap-to-choose buttons because Qt draws `<select>`
  popups in a separate window that the OpenVR texture never shows; tile movement now
  uses pointer events only because HTML5 drag is cancelled by Qt's offscreen platform;
  the overlay sets `VisibleInDashboard`, `MakeOverlaysInteractiveIfVisible`, and smooth
  scroll flags; it opens in front of the wearer's gaze (yaw only) instead of being
  head-locked; scrolling and SteamVR quit are handled; the keyboard reopens on re-tap
  and survives a re-render; native thumbnails share a bounded size budget.
- On the Frame, the updated helper compiled without warnings and a scripted test drove
  its controller-mouse path: unlock, 0.8 s hold (gear shown, no launch), and a drag
  onto a folder (drop highlight, `place_member` sent, tile moved).
- On the Frame, the native renderer compiled, opened an OpenVR texture, loaded the
  actual FrameWork panel, handled a synthetic Add-button click, and closed. Its
  behavior with headset controllers still needs a live acceptance test.

### Demonstrated on hardware before this update

- User-only installation, preflight, and both Steam UI injections succeeded.
- Left-side running apps were discoverable and opened from folders.
- The previous icon toggled the panel on the dashboard. The fifth test confirmed
  it did not show the panel over other apps.

### Still to test on the Frame

- Drag and long-press behavior with Steam's VR pointer input.
- The new Add form, tile gear, SVG artwork, and closed-state bar appearance.
- Immediate consolidation and recovery of original icons if the UI disconnects.
- Native overlay visibility over Desktop and games, controller events, keyboard
  entry, and memory/performance overhead in the headset.
- SteamOS update survival, latency, and sustained performance.

FrameWork remains a developer preview. The installer checks both injections and
rolls back to the previous release if activation fails.
