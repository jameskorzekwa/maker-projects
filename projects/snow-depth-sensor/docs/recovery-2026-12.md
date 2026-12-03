# First-snow recovery — 2026-12-03

## Findings and repair

James reported no working readings during the first snow. HA's real device
entities were unavailable, but UI-managed template helpers still displayed
37.0079 inches to the target, zero snow, and 99.3% battery. Their templates
explicitly returned `this.state` whenever the source was not numeric, with no
freshness limit. These were **held values, not evidence of a healthy device**.

The available voltage history showed 3.48 V on November 26 falling to 2.34 V
on December 1, followed by loss of reports. That was initially consistent with
depleted power, but is not a direct cell-voltage or capacity measurement.
**James found the main board was not powering on because a power wire had
become disconnected; he repaired it and power-cycled the assembly.**

At 19:50 UTC the controller reconnected with 3.398 V; ranging was still unknown
indoors. After outdoor placement and another power cycle:

- At 19:57–19:58 UTC the real distance sensor produced **32.2047 inches**.
- HA's existing 36-inch baseline and nearest-half-inch rounding produced
  **4.0 inches of snow**. No bare-ground recalibration was performed in snow.
- Battery voltage was **3.412 V** and charging reported **on**.

This establishes restored controller power and valid outdoor ranging.
It does not establish the historical cause of every missing frame or a measured
battery-capacity/energy-saving result.

## Software repair applied to HA

All four existing UI helpers were updated through supported options flows,
not `.storage` edits, on **19:59:44 UTC**:

- A finite numeric source is required; unknown/unavailable no longer silently
  reuses a helper's previous state.
- `last_reported` must be no more than 25 minutes old. `now()` reevaluation
  makes the check independent of source changes; visible expiration can lag
  until the next minute-boundary evaluation.
- Normal 15-minute sleeps retain fresh readings; a missing/expired source
  becomes unavailable instead of indefinitely claiming zero snow.
- Battery percentage now correctly shows unavailable because the retired
  cell's percentage curve is not calibrated for the replacement pack.

Exact payloads and tests are in
[`../home-assistant/`](../home-assistant/README.md). Eight native Jinja regression
tests passed, all eight templates rendered through the actual HA template API,
all four options flows completed, and live readback matched the expected
distance/snow/voltage/unknown-percentage behavior. Independent review found no
blocking defects. Scheduled expiration and unchanged-report recovery were not
independently exercised as live integration tests.

## Firmware and verification boundary

No diagnostic firmware was deployed. An exact ESPHome 2026.11.0 source audit
confirmed that WARN logging does not disable the UART debugger's parsing
callback. A proposed diagnostic parser was removed from the worktree once
outdoor measurement recovery made a reflash unnecessary.

The installed YAML and `wake_policy.h` matched the existing merged low-power
source before the investigation. Native DeviceInfo during observation reported
ESPHome **2026.11.2**, compilation time **2026-12-03 12:53:31 -0700**; this task
did not perform that firmware update.

Maintenance mode was temporarily enabled to capture diagnosis, then its
release was acknowledged at **19:59:04 UTC**, followed by a clean native API
disconnect. The subsequent observed automatic wake connected at
**20:13:33.421 UTC** and supplied fresh **32.0866 inches**, calculated
**4.0 inches of snow**, **3.398 V**, and charging on. HA confirmed maintenance
**off** at 20:13:33.606. The native API disconnected cleanly at
**20:13:38.734**, after **5.39 seconds connected**. This verifies restored
ranging and a short connected window followed by sleep, not exact
boot-to-sleep time or electrical consumption. The observer did not subscribe
to device states, leaving HA to satisfy the normal state-subscriber gate.

No current measurement, runtime-capacity test, or percentage battery-life
improvement is claimed.
