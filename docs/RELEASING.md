# Releasing FrameWork

The PC app offers updates from this repository's tags (Settings → PC Companion → Update Channel):

| Channel | Offers | Tag | Cut from |
|---|---|---|---|
| **Stable** (default) | Stable releases only | `vX.Y.Z` | `main` |
| **Test** | Stable and test releases, whichever is newer | `vX.Y.Z-test.N` | `dev` |

A test release sorts before its stable release (`1.0.29-test.1` < `1.0.29-test.2` < `1.0.29`), so
someone on Test moves to the stable release when it ships. PC apps before v1.0.29 read plain tags
only: they never see test releases.

Each tag's `release.json` names its tag and the Frame and PC versions it carries; the app offers
only the installs older than those. What's New shows the tag's `docs/RELEASE_NOTES.md` sections
newer than the installed version, so every release needs its section there.

## A test release

1. On `dev`: `python3 tools/bump_version.py 1.0.30-test.1` (the next number for that version).
2. Add `# FrameWork v1.0.30-test.1 (test) — title` at the top of `docs/RELEASE_NOTES.md`.
3. `python3 tools/run_tests.py`, commit, push `dev`.
4. Wait for CI to pass for that commit (`gh run watch`), then tag and push the tag:
   `git tag -a v1.0.30-test.1 -m "FrameWork v1.0.30-test.1" && git push origin v1.0.30-test.1`.

## A stable release

1. On `dev`: `python3 tools/bump_version.py 1.0.30`, then its release notes section (it may
   summarize the test releases before it), tests, commit, push, CI green.
2. Bring `main` to that commit: `git checkout main && git merge --ff-only dev && git push origin main`
   (`main` only ever moves forward to a tested `dev` commit). CI runs again for `main`.
3. Tag on `main` and push the tag: `git tag -a v1.0.30 -m "FrameWork v1.0.30" && git push origin v1.0.30`.

A tag is never moved or reused once pushed: a mistake gets the next number.

## Checks before any tag

- `python3 tools/run_tests.py` passes, and CI is green for the tagged commit.
- `tests/test_versions.py` (part of the run) confirms every copy of the version matches.
- For changes to the panel, the Bracer or the PC window: a look at the PC app (offscreen
  screenshots, see the roadmap's Phase I-4) and, when the change is in the headset, on the Frame.
