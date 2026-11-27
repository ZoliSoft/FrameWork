# Releasing FrameWork

The PC app offers updates from this repository's tags (the Updates tab → Update Channel; on the Frame, Settings → Updates):

| Channel | Offers | Tag | Cut from |
|---|---|---|---|
| **Stable** (default) | Stable releases only | `vX.Y.Z` | `main` |
| **Beta** | Stable and beta releases, whichever is newer | `vX.Y.Z-beta.N` | `dev` |

A beta sorts before its stable release (`1.0.30-beta.1` < `1.0.30-beta.2` < `1.0.30`), so someone
on Beta moves to the stable release when it ships. PC apps before v1.0.29 read plain tags only and
never see betas. v1.0.29 called the channel Test and reads only `-test.N` tags, so
`v1.0.30-test.1` bridges it: v1.0.29 on Test installs it, and from then on the channel is Beta.
Newer apps still read `-test.N` tags; new betas are always `-beta.N`.

Each tag's `release.json` names its tag and the Frame and PC versions it carries; the app offers
only the installs older than those. What's New shows the tag's `docs/RELEASE_NOTES.md` sections
newer than the installed version, so every release needs its section there.

## A beta release

1. On `dev`: `python3 tools/bump_version.py 1.0.30-beta.1` (the next number for that version).
2. Add `# FrameWork v1.0.30-beta.1 (beta): title` at the top of `docs/RELEASE_NOTES.md`.
3. `python3 tools/run_tests.py`, commit, push `dev`.
4. Wait for CI to pass for that commit (`gh run watch`), then tag and push the tag:
   `git tag -a v1.0.30-beta.1 -m "FrameWork v1.0.30-beta.1" && git push origin v1.0.30-beta.1`.

## A stable release

1. On `dev`: `python3 tools/bump_version.py 1.0.30`, then its release notes section (it may
   summarize the betas before it), tests, commit, push, CI green.
2. Bring `main` to that commit: `git checkout main && git merge --ff-only dev && git push origin main`
   (`main` only ever moves forward to a tested `dev` commit). CI runs again for `main`.
3. Tag on `main` and push the tag: `git tag -a v1.0.30 -m "FrameWork v1.0.30" && git push origin v1.0.30`.

A tag is never moved or reused once pushed: a mistake gets the next number.

## Windows installer

The release workflow builds `FrameWork-PC-Setup.exe` on Windows (`tools/build_windows.py`), installs,
runs, updates and uninstalls it there (`tools/windows/smoke-test.ps1`), and attaches it to the release
with its `SHA256SUMS` entry. The Tests workflow does the same for every push and keeps the setup
program as the run's `FrameWork-PC-Setup` artifact. Its version is `release.json`'s `pc_version`; the
pinned Python, PySide6 and Inno Setup downloads are in `tools/build_windows.py`.

## Steam Frame installer

The release workflow uploads `FrameWork-Frame.run` and its entry in `SHA256SUMS` alongside the
archives used by the in-app updater. Build the same files locally with
`python3 tools/build_release.py OUT_DIR` from a clean checkout of the release commit.

On the Steam Frame, download `FrameWork-Frame.run` and `SHA256SUMS` to the same folder. In Konsole
in Desktop Mode, open that folder and run:

```sh
sha256sum --ignore-missing -c SHA256SUMS
bash FrameWork-Frame.run --check
bash FrameWork-Frame.run
```

Run as the `steamos` user without sudo. The first command should report
`FrameWork-Frame.run: OK`. The second checks the embedded archive. The installer runs the usual
Steam access and readiness checks, builds native helpers when needed, and rolls back a failed update.

For a reinstall test, download `uninstall.sh` from the same release and verify it with
`SHA256SUMS`. Run `bash uninstall.sh` in Desktop Mode as `steamos`. This removes the installed
service and releases and keeps the saved layout and pairing. If the optional root Cooling
controller was installed, restore stock fan control before running the uninstaller.

## Checks before any tag

- `python3 tools/run_tests.py` passes, and CI is green for the tagged commit.
- `tests/test_versions.py` (part of the run) confirms every copy of the version matches.
- For changes to the panel, the Bracer or the PC window: a look at the PC app with
  `tools/screenshot_pc.py OUT_DIR` (every tab and Frame Controls page, offscreen, against a scratch
  configuration; `--only bracer` for one area, `--display` on the real desktop) and, when the
  change is in the headset, on the Frame.
