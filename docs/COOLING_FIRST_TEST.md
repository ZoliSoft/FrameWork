# Cooling: first active test on the Steam Frame

Date: 2026-11-08. The user ran `tools/cooling_smoke.py` as root on one Frame.
The test made no persistent controller or boot configuration changes.

## Preconditions

- Valve's `deckard-fan-control.service` was active and enabled with its stock
  unit and no drop-in override.
- Framey and its Frame Fan root override had been removed. A backup of the
  former user files is in the Frame's `~/Downloads/Framey_backup_2026-11-08.tar.gz`.
- The script found one `slg4ax46073v` fan controller, no fan alarm, and all four
  selected CPU/GPU temperature sensors below 70 °C.
- Before stopping the stock service, it armed a transient 45-second systemd
  timer to restart it. The script also restarts the service in its `finally`
  path and writes the stock configured maximum PWM of 55 before restart.

## Observations

| Stage | Requested PWM | Readback PWM | `fan1_input` | Hottest selected sensor |
| --- | ---: | ---: | ---: | ---: |
| Stock baseline | stock | 30 | 6,649 | 54.5 °C |
| After 4 seconds | 45 | 46 | 6,649 | 49.4 °C |
| After another 2 seconds | 55 | 55 | 9,411 | 49.0 °C |

The controller reported 46 after a request for 45, so exact immediate PWM
readback is not a valid success condition on this device. The tachometer did
not move during the 45 step; its response to that setting remains unproven.
It rose during the 55 step while temperatures stayed below the test ceiling.
This is evidence that the controller accepts manual PWM requests and that fan
speed can increase during the test. It does not establish a stable fan curve,
long-term thermal behavior, or reliable behavior after reboot.

After the test, `deckard-fan-control.service` was active and enabled, PWM was
back at the stock value of 30, the fan alarm was clear, and Framey was inactive.

## Next implementation step

Use **Cooling** as the optional right-rail module name and **Fan Control** as
its page title. The tab should use a simple fan symbol and theme accent when
selected. A module toggle in Framework settings should hide the tab and leave
Valve's stock fan service in control when disabled. Future active control needs
one privileged owner, an explicit stock hand-back, a watchdog, and a reboot
test before any profile is made persistent.
