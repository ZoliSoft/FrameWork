# FrameWork acceptance results

One row per try of a check in [ACCEPTANCE_TESTS.md](ACCEPTANCE_TESTS.md), newest last, written by
`tools/acceptance.py record`. A check is accepted when its latest result is a pass.

| Date | Build | Check | Result | Note |
|---|---|---|---|---|
| 2026-11-20 | 1.0.30-test.1 | Q-02 | pass | measured over SSH, SteamVR running: frameworkd 2.13% of a core over 30 s (2.2% before keep-alive); PC tray 0.00% / 93 MB, PC service 0.70%, window 0.37% / 476 MB; Frame service log silent for 15 min. Frame held 3 kept connections to the PC for 30 s. |
| 2026-11-20 | 1.0.30-beta.1 | D-02 | pass | user confirmed: the window reopens where it was closed |
| 2026-11-25 | 1.1.1-beta.5 | U-02 | pass | Installed the published standalone .run as steamos on the Frame after uninstall. Preflight found only loopback debugging and both Steam targets. Native helpers built, the service started, doctor verified both Steam injections, and the owner confirmed the Panel in the headset. Valve stock fan control remained active. |
