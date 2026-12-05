# Estimated battery percentage (2026-12-05)

The Home Assistant helper `01KXEXC2R9D8Q8JBMM3Z7S335S` retains entity ID
`sensor.front_yard_snow_depth_sensor_snow_sensor_battery_2` and now computes
a battery percentage, labeled **Snow Sensor Battery
(estimated)**. The label is set separately in the entity registry. Firmware,
calibration, and sleep behavior are unchanged.

## What it is

A **coarse, generic voltage heuristic**, not a validated state of charge. It
is not tuned to this cell's chemistry, capacity, age, or load, and must not be
read as remaining runtime.

- Source: the raw voltage entity
  `sensor.front_yard_snow_depth_sensor_snow_sensor_battery_voltage`. The
  firmware percentage entity (`…_snow_sensor_battery`) still reports `NaN`
  (see `low-power-2026-11.md`) and is not used.
- Piecewise-linear anchors (V → %): 3.3 → 0, 3.5 → 10, 3.7 → 30, 3.8 → 50,
  3.9 → 70, 4.05 → 90, 4.2 → 100. Linear between anchors, rounded to a whole
  percent; 0 at or below 3.3 V, 100 at or above 4.2 V.
- A non-numeric, non-finite, or implausible voltage (outside 2.0–4.5 V)
  yields no value and the helper is unavailable.
- Freshness matches the other helpers and uses the same raw voltage source's
  `last_reported`: available for the selected sleep interval (30, 60, 180, or
  360 min) plus 15 minutes, otherwise 1,500 seconds. Unchanged but freshly
  reported voltages stay available; stale readings become unavailable rather
  than holding an old percentage.

## Why it is only an estimate

- Voltage is sampled while the node is awake (Wi-Fi and sensor load), so load
  sag can make the estimate read low.
- Temperature shifts the voltage curve; cold can make the estimate read low.
- While the solar charger is charging, terminal voltage rises above resting
  voltage and the estimate reads high (for example 3.41 V while charging
  reported on in `recovery-2026-12.md`).
- The flat middle of a lithium-ion curve means small voltage errors produce
  large percentage swings between about 3.7 and 3.9 V.
- The old discharge curve from the previous cell is deliberately
  not reused; nothing here was measured against this cell.

Treat the trend and the voltage itself as the primary signals. A validated
state of charge would need a fuel gauge or a measured discharge curve for this
cell under its real load and temperature.

## Verification

`projects/snow-depth-sensor/home-assistant/test_helper_options.py` renders the
shipped template and checks anchors, midpoints, clamps, monotonicity,
whole-percent output, invalid and implausible voltages, expiry, unchanged fresh
values, and every sleep-schedule grace window.

All 42 HA Python tests passed. The actual HA template renderer also verified
2.898/3.3 V → 0%, 3.4 → 5%, all remaining anchors, the upper clamp, and rejection
of 4.501 V, `unknown`, and `nan`. These were **render-only test inputs**; no
device entity was overwritten or spoofed.

On December 5 the supported options flow completed and a separate options
flow read back the exact shipped JSON. The entity-registry label and zero
decimal display precision were applied, preserving the original entity ID.
The unused firmware percentage entity is hidden from auto-populated dashboards
(`hidden_by: user`), not disabled or deleted; existing references and history
are preserved. Explicit cards using it must select the estimated `_2` helper.
The Weather dashboard's `snow-sensor` view was inspected: it did not reference
either battery entity, so no cards there were rewritten. Other dashboards and
automations were not exhaustively audited; their existing references were
not changed.
At 17:56:47 UTC the helper remained correctly **unavailable**: the latest raw
voltage was 2.898 V from 12:27 UTC, far beyond its 75-minute freshness limit.
Rendering that historical voltage computes 0%, but publishing it as current
would hide the outage. The calculation is installed; a fresh numeric reading
and recovery in the live UI remain unverified until the device reconnects.
