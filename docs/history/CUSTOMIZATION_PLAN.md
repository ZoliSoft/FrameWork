# Customization work

Current source baseline: **v1.0.22 development**, reviewed November 12. See the
[master roadmap](../FrameWork_Master_Roadmap_v0.5.md) and [live-state receipt](STATE_REVIEW_2026-11-12.md)
for enabled settings, deployment evidence and open acceptance gates.

## Implemented

- A painter's palette tab in the FrameWork rail.
- Eight built-in themes (Classic, Ember, Mint, Nature, Ocean, Moonlight, HEV and High contrast)
  and up to 20 named custom palettes. A custom palette can
  edit 13 colors, be saved, renamed, previewed, applied, or deleted. Custom theme
  management opens in one modal; color swatches and sliders replace hex entry.
  Apply and Cancel control the preview. Profiles are stored in the atomic FrameWork layout
  configuration. The panel and taskbar entry receive the same saved palette.
  No Steam UI bundle is patched.
- A compact video dropdown with in-panel WebM preview and selection through Steam's
  own startup settings. A catalog of installed Steam clips plus validated custom WebM
  import to the Frame's detected movie folder (`config/uioverrides/movies`). Import preserves
  the source and uses an atomic, content-named copy. Only files under the Frame
  user's home folder, at most 80 MB and 2 minutes, are accepted. Video must use
  VP8, VP9, or AV1 at up to 1920 × 1200; optional audio uses Opus or Vorbis.
- Custom Boot Videos opens a themed modal for choosing a source folder on the Frame,
  listing WebM files directly in it, and adding, previewing, setting, or removing
  imported clips. The source defaults to `~/Documents/FrameWork/Boot_Videos`; the saved folder is created
  when needed. Files are offered newest first.
- Clips FrameWork imported (`framework_<name>_<hash>.webm`) can be removed. If the
  clip is Steam's current startup movie, Steam is switched to its default first; if
  Steam's settings are unreachable the file is kept. Hand-placed clips are never removed.

## Owned Points Shop startup movies

Steam's client on the Frame keeps a customization store (`PopulateStartupMovies`,
`DownloadMovie`, `SetStartupMovie`, `RemoveMovieFromDisk`) and `SteamClient.CommunityItems`
(`DownloadItemAsset`, `GetItemAssetPath`, `RemoveDownloadedItemAsset`), but the Frame's
dashboard has no Customization screen. `framework/steam_movies.py` finds that store in
Steam's module registry by those unminified method names. It requires only the module whose
source names them, so no other Steam code runs. Owned movies come from Steam's own
`GetProfileItemsOwned` call. Downloads land in `~/.local/share/Steam/config/communityitemscache/startupmovies/`
and are served as `/communityitemscache/startupmovies/<itemid>_<hash>.webm`. Selection writes
`startup_movie_id` = the community item id and `startup_movie_local_path` = that URL, as
Steam does, with readback and rollback. Previews of undownloaded clips stream from Steam's CDN
(`MEDIA_CDN_COMMUNITY_URL` + `images/` + item path); only `*.steamstatic.com` URLs are accepted.
Verified on the Frame on 2026-11-09 against 9 owned movies: download, select, read back,
remove (with fallback to default), and restore.

## Startup video validation and remaining work

The Frame's Steam UI bundle has a `SteamClient.Customization.GetLocalStartupMovies`
method in `SharedJSContext`, but the SteamVR dashboard contexts do not expose it.
A temporary copy of a built-in WebM was discovered in `config/uioverrides/movies`
and was not discovered in the older `steamui/overrides/movies` path. Steam's
`SetSetting` API accepted that test movie as the selected startup path, reflected
the new value, and restored the previous selection. Valve's
[Steam startup movie announcement](https://www.steamdeck.com/en/news?p=121)
documents the older `steamui/overrides/movies` path for Steam Deck. The Frame's
current client uses `config/uioverrides/movies`.

FrameWork selects locally discovered custom clips, Steam default and owned Points
Shop movies through Steam's store as described above. Download and Preview are
separate from Set in the current UI. The account setting is read back
after each change; failed changes restore the prior ID, path, and shuffle state.
The dashboard can load metadata from the custom movie URL. The native panel's
Qt WebEngine fully loaded a built-in 1920 × 1080 WebM from its `file://` URL
(`readyState` 4, no media error) in an offscreen test helper on 2026-11-09.
Visible playback with audio in the headset and actual cold-boot playback still
need an observed test with the user's chosen movie. MP4 conversion is future work.

## Splash, passthrough and Chaperone

Logo and Background each have Preview, Save and Remove controls. Sources are validated
2048 × 2048, 8-bit RGB/RGBA PNGs in `Root/Splash_Images` (20 MB maximum). The PC Frame
Controls bridge can copy eligible PC splash PNGs to the Frame. The v1.0.18–1.0.20
content-root location is superseded; installers migrate PNGs back into `Splash_Images`.
An actual boot still needs to confirm the selected logo/background and timing.

Customization also exposes SteamVR's own passthrough color/content-matching and Chaperone
style, color, opacity, activation distance, wall height and floor-bound settings through
the allowlist in `framework/vrsettings.py`. SteamVR must be running. These controls exist
in source and in the deployed shared UI; their visual effects and stock restoration still
need headset acceptance. The unsupported Center Marker control was removed.

## Controller laser pointers

SteamVR 2.17 added a [Dashboard laser pointer length preference](https://steamcommunity.com/app/250820/announcements/).
That preference describes the dashboard beam. OpenVR's
[overlay API](https://github.com/ValveSoftware/openvr/wiki/IVROverlay_Overview)
lets an app draw and receive input in its own overlay, but does not provide a
verified global style override for SteamVR's pointer and every game's ray.
Games can render their own rays. Replacing the global pointer therefore needs
separate SteamVR and game integration; a FrameWork-only cursor would not meet
the requested scope. Keep this section informational until a supported route is
identified and tested in local and streamed games.

## Apply System-Wide (Steam and SteamVR themes)

Implemented as an opt-in switch, **Apply System-Wide**, under Customization → Themes.

Every surface Steam draws in the headset is a steamwebhelper page (CDP port 8080):
`valve.steam.gamepadui.main`, `.bar`, `.frame.menu.*`, `.floatingfooter`, `.keyboard`,
`.tooltip.*`, `.volumelevel`, `.barpopup.*` and `.notifications`. SteamVR's settings
dashboard, its keyboard and the controller binding UI, including the dashboard window
chrome (move bar, resize corner, window buttons), are vrwebhelper pages at
`http://127.0.0.1:27062/dashboard/` (CDP port 8087, loopback only).

Steam's UI hard-codes most colors (about 11,800 of 26,000 rules), so variable overrides
alone cannot theme it. `modules/customization/system_theme.js` instead classifies each
color in Steam's own stylesheets by hue and saturation. It uses no class names, so
generated class names changing in a Steam update do not break it:

- saturated Steam blues (hue 186–226°) take the theme accent's hue and saturation;
- blue-grey surfaces (hue 192–242°, low saturation) take the theme background's hue;
- greys, white text, status red/amber/green, and Steam's collection-tag palette stay as-is.

Each color keeps its lightness, so Steam's contrast, keyboard legibility and warning
colors survive any palette. Rules are edited in place, which leaves the cascade untouched,
and every edit is logged so turning the switch off restores Steam's exact values.
Visible pages are processed in 12 ms slices; hidden popups in one pass, because Chromium
throttles their timers. New stylesheets are themed as Steam loads them.

`framework/system_theme.py` keeps every page in sync: within 2 s for new pages, and
re-checked every 30 s in case a page reloaded. Classic, disabling Customization, turning
the switch off, or a FrameWork shutdown restores Steam's colors. Nothing on disk changes,
so restarting Steam also returns the stock look. Measured on the Frame on 2026-11-09:
12 surfaces themed within 5 s (about 4,800 edits per Steam page) and restored to 0 edits.

Not reachable: the SteamVR compositor (loading screens, chaperone, laser pointer), which
is native rendering, and games' own UIs. A few icons that Steam draws as inline SVG keep
their own color (for example, the notification dot).
