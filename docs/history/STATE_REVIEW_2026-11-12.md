# Application state review — 2026-11-12 (Pacific)

This receipt supports the [current roadmap](../FrameWork_Master_Roadmap_v0.5.md). Review included source inspection, local automated tests, local PC installation checks and read-only SSH inspection of the booted Frame. No device settings, services, fan profile or installed code were changed. No headset visual/input test, cold-boot playback observation, sustained thermal test or performance benchmark was performed.

## Source and release state

- Checkout: `dev`, commit `3c1eaff6981911b686ce8203710629e671ef0c19`, subject “FrameWork v1.0.22 (dev): Control Bar tabs, notifications, system theme and smooth resize”.
- Local `main` and newest local tag: v1.0.21 at `5974521`. Remote publication was not checked. `release.json` on `dev` declares Frame and PC 1.0.22.
- At review start, application source was clean. `docs/CLAUDE_HANDOFF_CUSTOMIZATION_2026-11-09.md` was already untracked and was preserved.
- Source inspection covered core/configuration/module registry, overlay lifecycle and native rendering, Cooling ownership/controller installation, audio/notifications, customization/appearance, backup/restore, telemetry, desktop RPC/utilities, PC GUI and update/installation paths. Earlier device observations in release notes and the customization plan remain historical receipts.

## Live Frame receipt

`python3 ~/.local/share/framework/current/frameworkctl.py doctor` succeeded over SSH:

| Check | Observed result |
|---|---|
| FrameWork | v1.0.22; user service active |
| Platform | ARM64, Python 3.14.3; SteamOS 0.5.8, build 20261106.6144341; kernel 7.2.0-g344f27110f05 |
| Main / bar injection | Both ready |
| Layout | Present; recovery false; two folders; nine assigned icons |
| Native renderer | Installed; helper process present. The diagnostic's “starts on first open” wording is stale: current `keep_warm()` prestarts it while SteamVR runs. |
| Conflicts | None reported; Framey inactive |
| Installed user release | `~/.local/share/framework/releases/v1.0.22-20261112074119-432264` |

SHA-256 comparison matched all 18 inspected installed source files to the checkout: `framework/{server,overlay,config,backup,audio,notifications,vrsettings,cooling,customization,system_theme,splash,stream_indicator}.py`, both Dock/Folders JavaScript files, `modules/customization/system_theme.js`, `native/frame_overlay.cpp`, `native/panel.html`, and `tools/cooling_controller.py`. This checks source-file deployment; it does not establish that the compiled native executable corresponds to that C++ source. `release.json` was absent from the installed user release, so the version receipt comes from `doctor`, not an installed manifest.

Saved configuration showed:

- All seven built-in modules enabled.
- HEV theme, system-wide recoloring on, no saved custom themes.
- App consolidation and sounds on; Medium icons; left navigation; panel and bar gaps 0.5 cm.
- Panel attached on the right; detached Control Bar saved across the full window (`strip.dock = 3`); Large clock and battery; migrated Steam controls hidden. These are saved choices, not observed alignment/visibility.
- Cooling enabled with Custom selected; no named saved fan profiles.
- Boot videos, splash images and logs in their respective `~/Documents/FrameWork` subfolders; transfer folder saved as `~/Documents/FrameWork` itself. Splash configuration file present. This review did not inspect the selected startup movie or prove cold-boot video/splash playback.

### Privileged Cooling deployment gap

`deckard-fan-control.service` was active/running through `/etc/systemd/system/deckard-fan-control.service.d/framework-cooling.conf`, executing `/var/lib/framework-cooling/controller.py`. The installed root files do **not** match the source:

| File | Installed SHA-256 | Checkout SHA-256 |
|---|---|---|
| `controller.py` (`tools/cooling_controller.py` in source) | `67f57c3342551edfade88f59860965cb08f0b278fbd2882541ca1364e9944ec1` | `cd0352045d3b0358b283bdd6059100418fd30eae9d8c25ffd1d3874f3b69ac3d` |
| `cooling.py` | `b89f9a46f48c54a4c042b4931bfb1921bd7c4147ab6279d2092b9cc824f35cf8` | `1f74639d3cc51e5bbe9059a2ac659e40fbe490c76c0b55072da3563847527482` |
| `conflicts.py` | Absent | `130c403524518e8ca175c47842baeaf753ba812b39e27bd65dd08788506e6557` |

The read-only fan sample reported controller service active, one fan device, alarm 0, PWM 60, raw tachometer 8174 and stock-scaled estimate 4087 RPM; reported CPU/GPU temperatures ranged from 43.0 to 55.7 °C. These readings establish only that sample. They do not validate the current source's root conflict fallback, sustained thermal behavior or restoration under faults. The newer root wrapper still needs installation through `tools/install-cooling-root.sh` and separate acceptance.

### Native renderer warnings

This boot's FrameWork warning-level journal included `QRhiGles2` temporary-context/context creation failures, “This plugin does not support createPlatformVulkanInstance”, “QVulkanInstance: Failed to initialize Vulkan”, and “Unable to detect GPU vendor.” The helper process and injections were present. These warnings alone do not establish whether the final OpenVR texture path failed or recovered; correlate them with actual headset visibility and renderer logs before closing the native regression gate.

## Local PC receipt

`framework-pc.service` and `framework-pc-gui.service` were active. `framework.service` was inactive on the PC, as distinct from the active headset service. Installed `framework_pc.py` reports 1.0.22; installed `framework_pc.py`, `framework_gui.py`, `frame_install.py` and `frame_panel.html` matched the checkout byte for byte. No GUI interaction or loaded-process version verification was performed.

## Validation

- `python3 -m unittest discover -s tests -v`: **241 passed**.
- Every `tests/*.mjs` file executed with Node: **31 tests passed across seven files** (5 + 5 + 3 + 4 + 7 + 3 + 4).
- Coverage includes configuration and RPC validation, Cooling profile/conflict handling, installer rollback, overlay placement/lifecycle, Steam action routing, streaming gates, themes, desktop utilities and PC layout/update behavior. Frame backup RPC has coverage; full desktop backup/restore, native C++ rendering and hardware behavior are not established by these suites.
- Documentation verification: all 13 relative Markdown links resolve, code fences are balanced across the six updated/new documents, and `git diff --check` passes.

## Roadmap corrections

The previous roadmap still described fallback-by-default, lazy native startup with a 90-second idle exit, an uncommitted Dashboard, splash PNGs in the content root and future clipboard/files/basic audio. Those descriptions are superseded. Current work is acceptance and hardening of the deployed v1.0.22 feature set. Remaining approved directions are controller-relative Quick Controls after stabilization, laser ownership research, secure transport/transfer improvements, optional incident capture, stock performance measurement, and conditional overdrive feasibility research. Worker isolation, shared telemetry/action contracts, compatibility management and an SDK remain incomplete platform work.

Code inspection also found a recovery limitation: Frame restore saves replaced Frame settings, but PC restore writes PC settings before requesting Frame restore, requires an application restart and does not currently back up the PC settings it replaces. A combined ZIP therefore does not provide atomic two-device rollback. The roadmap and acceptance checklist retain this as hardening work.
