# Estimated battery percentage (2026-12-05)

The Home Assistant helper `01KXEXC2R9D8Q8JBMM3Z7S335S` retains entity ID
`sensor.front_yard_snow_depth_sensor_snow_sensor_battery_2` and computes a
battery percentage, labeled **Battery (last reported estimate)**. A companion
timestamp sensor, `sensor.front_yard_snow_depth_sensor_battery_reading_time`
(**Battery reading time**, `home-assistant/battery-reading-time.json`), shows
when that voltage was last reported. Labels are set separately in the entity
registry. Firmware, calibration, and sleep behavior are unchanged.

> **Current policy (owner correction, 2026-12-05):** the estimate is the
> **last reported** value and stays visible when stale, so an outage shows the
> last known estimate and its reading time instead of "unavailable". It is
> **not** a claim about the battery's live, current charge; read it together
> with the reading time. The first deployment earlier on December 5 expired
> the estimate after the sleep-based freshness window; that behavior is
> **superseded** and must not be restored. Snow depth, distance, and voltage
> helpers keep their freshness expiry unchanged.

Retention relies on HA retaining the raw voltage's numeric state. This is not
a separately persisted last-good cache: an HA restart or ESPHome reload while
the node is offline can make the source unknown and the estimate unavailable.
The timestamp is HA's source report time, not an independent physical
acquisition clock; restoration behavior across HA restarts is unverified.
No HA restart was performed on the live system to test that boundary.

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
- Availability requires a plausible voltage and a valid, non-future
  `last_reported` on the raw voltage source. There is **no age limit**: a
  stale reading keeps its last estimate. Missing, invalid, or future-dated
  report times make the estimate and the reading-time sensor unavailable.
- The reading-time sensor renders the source's `last_reported` (never
  `now()`), with the same availability. An unchanged voltage that is newly
  reported advances the reading time.
- *Superseded (initial deployment only):* the estimate used to expire after
  the selected sleep interval (30, 60, 180, or 360 min) plus 15 minutes, or
  1,500 seconds by default, as the other helpers still do.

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
shipped templates and checks anchors, midpoints, clamps, monotonicity,
whole-percent output, and invalid and implausible voltages. It asserts that the
battery estimate stays available long past every sleep-schedule window (up to
a year), that future, missing, or invalid report times are rejected, and that
snow, distance, and voltage still expire on each schedule. Reading-time tests
load `battery-reading-time.json` and check rejection of missing, invalid, or
future times, that a stale reading renders the source time rather than
`now()`, and that a new report of an unchanged value advances it. Mutating the
JSON to restore expiry, drop expiry from the voltage helper, render `now()`,
or accept future times each makes the suite fail.
The corrected policy passes **51 tests** across the HA Python suite.

For the initial (superseded) deployment, all 42 HA Python tests passed. The actual HA template renderer also verified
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
*Superseded:* at 17:56:47 UTC the initial deployment showed the helper
**unavailable**, because the latest raw voltage (2.898 V at 12:27 UTC) was
beyond its 75-minute freshness limit. The owner rejected that outcome.

After the correction was applied live, the estimate showed **0%** (from that
2.898 V reading) under the name **Battery (last reported estimate)**, and the
reading-time sensor showed **2026-12-05T12:27:38+00:00**. That 0% is a
historical estimate from the 12:27 UTC report, not a live measurement.
A fresh report and the reading time advancing in the live UI remain
unverified until the device reconnects.
