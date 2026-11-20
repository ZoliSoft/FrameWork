# FrameWork customization handoff — 2026-11-09

## User request

The user wants the Theme section simplified to one **Custom Themes** button that opens a modal for creating, editing, and deleting saved themes. Theme colors should use a visual picker instead of hex text entry. Startup videos should use a dropdown instead of rows, support preview, support custom videos and selection, and be tested on the Steam Frame.

The user previously authorized deploying revisions to `steamos@frame`. The Frame is on and reachable. Do not ask again for ordinary reversible deployment. Do not reboot the Frame or Steam without considering disruption to the user's session. The user just asked for this handoff because usage is nearly exhausted; stop active implementation after writing it.

## Repository state

Workspace: `/mnt/Data/FrameWork`. There are many pre-existing uncommitted changes from prior FrameWork tasks. Preserve them; do not reset or commit the entire worktree. This turn changed:

- `modules/dock_folders/main_ui.js`: theme management modal with swatch presets and Hue/Intensity/Brightness sliders; main Theme section has one **Custom Themes** management button alongside existing Apply/Cancel preview controls. Startup video choices are in a collapsed, in-panel dropdown, with Preview and Use for startup actions. HTML5 video preview picks a local `file://` URL in the native panel and a Steam loopback URL in the dashboard fallback.
- `framework/customization.py`: corrected custom import and catalog path to `~/.local/share/Steam/config/uioverrides/movies`; catalog now supplies unique IDs, Steam URLs, file URLs, and selectability. Import accepts WebM video up to 1920 × 1200 (previously 1920 × 1080), 30 seconds, 80 MB.
- `framework/steam_movies.py` (new): reads `SharedJSContext` startup settings and local movies using CDP; writes the same Steam client setting fields the installed Steam UI uses (`startup_movie_id` 16000, `startup_movie_local_path` 16001, `startup_movie_shuffle` 16002) through `SteamClient.Settings.SetSetting`; verifies readback and restores the previous state on failure. Selection is restricted to custom movies Steam reports as discovered or Steam default.
- `framework/server.py`: exposes startup status, imported movie ID, and `select_startup_movie` RPC; keeps existing theme RPCs.
- `install.sh`: compiles the new `steam_movies.py` during installation.
- `tests/test_main_ui.mjs`, `tests/test_customization.py`, `tests/test_steam_movies.py` (new): updated UI, import path, setting encoding, selection, and rollback coverage.
- `docs/CUSTOMIZATION_PLAN.md`, `docs/RELEASE_NOTES.md`, `docs/ACCEPTANCE_TESTS.md`: updated.

## Current deployment and confirmed tests

The updated four runtime files (`framework/customization.py`, `framework/steam_movies.py`, `framework/server.py`, `modules/dock_folders/main_ui.js`) are **already deployed** to the current Frame release. Deployment backup: `/home/steamos/.local/share/framework/customization2-backup-20261109163504`. The deployment restarted `framework.service`; `frameworkctl.py doctor` found main and bar injections ready, configuration recovery false, and service active.

Local tests before deployment: 159 Python tests passed, all 6 Node test suites passed, `git diff --check`, Python compilation, and JS syntax checks passed.

On the Frame, a reversible end-to-end test called `import_movie` on a copy of Steam's built-in `steam_os_startup.webm`, verified that the generated custom movie appeared in the correct override folder, selected it through `SteamMovieSettings.select`, confirmed Steam read back its URL, then restored the original startup setting (`path=''`, `id='0'`, `shuffle=false`) and removed the temporary imported clip. Output was:

```
BEFORE {'path': '', 'id': '0', 'shuffle': False}
IMPORTED framework_steam_os_startup_8e89e1bced0df58f.webm True /uioverrides/movies/framework_steam_os_startup_8e89e1bced0df58f.webm
SELECTED {'path': '/uioverrides/movies/framework_steam_os_startup_8e89e1bced0df58f.webm', 'id': '0', 'shuffle': False}
RESTORED {'path': '', 'id': '0', 'shuffle': False}
```

An earlier path probe placed and removed a temporary clip in both candidate folders. `SteamClient.Customization.GetLocalStartupMovies()` returned `[]` for `steamui/overrides/movies`, and returned `/uioverrides/movies/framework_path_probe.webm` for `config/uioverrides/movies`. This is why the import path changed. Steam's installed JS bundle uses those three startup setting fields and its own `SetSetting` helper. [Valve's Steam Deck announcement](https://www.steamdeck.com/en/news?p=121) documents the older override path, but the live Frame test determines this Frame build's path.

## Remaining work

1. **Native preview test was prepared but has NOT been run.** Local script `/tmp/framework_native_preview_test.py` starts the native overlay helper in test mode with its separate overlay key, loads a built-in WebM through a `file://` URL, and reads `video.readyState`, dimensions, and media error. Copy it to the Frame and run it if still available. It may need small fixes; the last action before interruption was about to run it. This checks Qt WebEngine metadata loading, not visual headset playback. Do not leave the test helper running.
2. **Headset interaction check remains.** Open FrameWork Customization on the headset. Confirm the Custom Themes modal is usable with controllers, color swatches and sliders work, it scrolls, SteamOS keyboard edits the theme name, and the native video preview actually displays video and audio. The JS test proves DOM behavior, not headset ergonomics or media codecs.
3. **Cold boot playback remains unverified.** The Steam startup setting accepted and read back the temporary custom movie, but the Frame was not rebooted. Once the user selects their own video, a later cold boot should confirm actual playback. Avoid claiming boot playback is verified until observed. The firmware splash is separate.
4. Consider improving preview behavior if autoplay is blocked. A CDP test in the Steam dashboard loaded WebM metadata from `/uioverrides/movies/...` but `video.play()` on a *hidden* test element returned `AbortError: video-only background media was paused to save power`. The actual visible modal may play; it includes controls and an error/fallback message. The native panel uses `file://` and needs its own check.
5. Review UI behavior on device for possible small bugs. In particular, the theme modal is appended inside `#framework-main` with the existing `fw-confirm-backdrop` style. The profile picker and color picker are in the modal; main Theme cards still show all built-in and user themes for preview. The startup dropdown includes built-in Steam clips marked **Preview only**, Steam default, and custom clips that are selectable. Points Shop movies remain managed in Steam's own settings.
6. If further changes are made, rerun the full suites and deploy only the exact changed runtime files. The current release lives at `~/.local/share/framework/current` on `steamos@frame`. The deployment script used this turn is `/tmp/framework_deploy_customization2.sh` locally and on the Frame; it backs up old runtime files before extracting `/tmp/framework-customization-update.tar` and restarting the user service. Build a fresh archive after any edits.

## Helpful temporary probes on the Frame

- `/tmp/framework_movie_probe.py`: reads Steam movie API and `settingsStore` values in `SharedJSContext`.
- `/tmp/framework_preview_probe.py`: tests a muted movie in the Steam dashboard. Its hidden element loaded metadata but playback was paused by Steam for power saving.
- `/tmp/framework_customization_e2e.py`: reversible import and selection test; it cleans up its temporary clip and restores default.
- `/tmp/framework_native_preview_test.py`: **local only so far**, prepared native Qt WebEngine metadata test.

## Scope notes

The global SteamVR theme and global controller laser pointer requests from earlier turns remain infeasible through a supported public SteamVR API on this build. Current work only themes FrameWork surfaces. The startup selection uses an internal Steam client setting and should be checked after Steam updates; the code fails closed if the expected `SharedJSContext` or movie discovery is missing.

## Follow-up by Claude — 2026-11-09 (evening)

Done and deployed to the Frame (backup `~/.local/share/framework/customization3-backup-20261109164409`;
deploy script `/tmp/framework_deploy_customization3.sh`, archive `/tmp/framework-customization3.tar`).
`doctor` passed afterwards; the service log was clean.

- **Remaining item 1 done:** the native preview test ran. `steam_os_startup.webm` does not exist on this
  Frame build, so it used `startup_machine.webm`: `readyState 4`, 1920 × 1080, no media error. The test
  helper exited; only the production overlay remained.
- **Fixes:** the preview `<video>` is reused across re-renders, so state pushes no longer restart it.
  Renders wait while a color slider is dragged. Save/Import enable as the user types; they used to
  stay disabled until the next render. Startup rollback restores every field even if one write fails,
  and it keeps the original error.
- **Streamlining:** `customization.importable_movies()` lists WebM files in Downloads/Videos/Desktop/home
  for one-tap import. The new `remove_startup_movie` RPC deletes only `framework_<name>_<16hex>.webm`
  clips; it switches Steam to default first if that clip is selected and keeps the file if Steam is
  unreachable. Clip names no longer show the `framework_` prefix or the hash.
- **Polish:** the dropdown shows the current clip and groups built-in Steam clips as preview-only.
  "Now playing at startup" appears above it. Presets keep the color picker open for slider tuning,
  the chosen preset is outlined, and the grid swatch updates live.
- Live reversible e2e (`/tmp/framework_customization3_e2e.py` on the Frame): found file → import →
  select (read back) → remove (Steam fell back to default) → original `{path:'', id:'0', shuffle:false}`
  restored; no leftovers.
- Tests: 165 Python, 23 Node, `git diff --check`, py_compile, JS syntax all pass.

**Apply System-Wide (later the same evening):** a global Steam/SteamVR theme *is* feasible.
Codex's "no supported API" was true, but every headset surface is a Steam or SteamVR web page that
FrameWork can reach over loopback CDP. See "Apply System-Wide" in `docs/CUSTOMIZATION_PLAN.md`.
New: `framework/system_theme.py`, `modules/customization/system_theme.js`; the CDP transport
now allows ports 8080 and 8087 only; `customization.system_wide` config; `set_system_theme` RPC.
Deployed (backup `system-theme-backup-20261109165304`). A live run through the real panel binding
themed all 12 surfaces and restored them exactly. **Left off**, so the user can opt in.

**Owned Points Shop startup movies (later):** listed, previewed from Steam's CDN, downloaded
through Steam's own store on "Download & use", removable. See "Owned Points Shop startup movies"
in `docs/CUSTOMIZATION_PLAN.md`. Deployed (backup `owned-movies-backup-20261109170500`); a live
e2e with Paddles passed and was fully reverted (selection is Steam default, cache empty).

Still open: headset ergonomics check (item 2), visible playback with audio in the headset, and
cold-boot playback (item 3). Nothing is committed yet.

## Follow-up (Claude, 2026-11-09 ~21:50): streaming-only Tweaks, dialog layout, desktop parity

- Built on Codex's finished desktop/companion work; only `framework/server.py`, `framework/vrsettings.py`,
  `modules/dock_folders/main_ui.js`, `pc/framework_gui.py` and their tests changed.
- Found and fixed a live mismatch: the Frame had Codex's `server.py` (which uses
  `vrsettings.STREAMING_SETTINGS`) but the older `vrsettings.py`, so every Tweaks `set_vr_setting` would have
  raised. Both are now deployed together (backup `~/.local/share/framework/streaming-lock-backup-20261109214705`).
- Tweaks: streaming settings show their values but are greyed (`fw-locked`) with a "Not streaming" note
  until a PC stream runs; the server refuses them too. PC values read while reachable are kept in
  `~/.config/framework/pc_vr_saved.json` and shown read-only when the PC is offline.
- New read-only RPC `streaming_status` (`{active, links}`); the desktop VR Link page polls it over SSH
  every 10 s while that tab is shown and locks its controls the same way (`vr_link_state()` in `framework_gui.py`).
- Dialogs: shared `dialogHead()` (title + close icon) replaces Close rows; `fieldRow()` puts folder field,
  Save and a refresh icon on one line; New theme is a grid card; picker Done is in its header. Tests now
  find these by aria-label (`Close Custom Boot Videos`, `Close Splash Images`, `Close preview`, `Save folder`,
  `New theme`).
- Desktop files were copied to `~/.local/share/framework-pc/` (backups `*.backup-<timestamp>`); the running
  GUI process was not restarted.
