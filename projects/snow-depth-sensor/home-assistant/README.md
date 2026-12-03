# Snow sensor Home Assistant configuration

## Calibration package (pending deployment)

[`calibration.yaml`](calibration.yaml) adds persistent, atomic calibration
requests; [CALIBRATION.md](CALIBRATION.md) describes expiry and confirmed
dashboard controls. The Snow Depth helper options now consume coherent
on-node calibrated depth. Verify the new entity after flashing before applying
these options; the deployment observations below describe the earlier helper.

## Forecast package and deployment status

[`package.yaml`](package.yaml) supplies forecast advice independently of the
sleeping sensor; [FORECAST.md](FORECAST.md) describes provider validation.
On 2026-12-03 it was installed as
`/config/packages/snow_sensor_schedule.yaml`; `ha core check` passed.
After `template.reload` and the `snow_sensor_refresh_forecast` event,
`sensor.front_yard_snow_depth_sensor_forecast_sleep_minutes` was verified at
**360**, reason **`both_forecasts_clear`**, with 12 future hourly slots per
provider and `valid_until` approximately 35 minutes ahead.
The automatic 15-minute refresh was also verified at **20:30:00 UTC**,
still **360**, reason **`both_forecasts_clear`**.

This is HA advice, not proof that the device selected six hours: existing snow
caps clear-weather sleep at three hours after the local hold expires.
The adaptive firmware was uploaded **2026-12-03 20:28 UTC** after a successful
HA Builder build (795,107-byte image). Its new running build and fresh
measurements were verified, with selected sleep **30.0 minutes**, reason
**`local accumulation hold`**. Existing ground snow explains this initial
cautious hold; active accumulation is not established. The automatic wake at
**20:58:04.102 UTC** verified the same build, fresh **32.0866127 in** distance
and **3.424 V**, retained **30-minute local hold**, and maintenance off. See the
[adaptive sleep record](../docs/adaptive-sleep-2026-12.md).

## UI template helper options

`helper-options.json` maps existing HA config-entry IDs to desired sensor
options-flow inputs, in order: Snow Depth, Distance, Voltage, Battery. It is
not YAML integration configuration or a `.storage` replacement. Use each
object with the corresponding existing helper's options flow; preserve other
existing entry metadata. Availability belongs under
`additional_options.availability` (HA 2026.12).

The distance source already reports **inches**. The calibration candidate passes through
the node's calibrated half-inch-rounded, zero-floored measurement rather than
recomputing it against a fixed baseline in HA. Pass-through helpers preserve
their source's numeric measurement.
Every helper retains its device association, unit, device class, and
`measurement` state class.

The displayed **4.0 in** is a calculation, not verified physical snow depth:
James measured **6.5 in directly under the sensor** on December 3.
Calibration is being implemented separately in worktree
`snow-calibration-20261203`; the adaptive deployment does not establish
absolute depth accuracy.

Availability requires a finite numeric source and a valid `last_reported`.
The live freshness limit is the device's selected sleep minutes plus
15 minutes, inclusive: 45, 75, 195, or 375 minutes for selections of 30, 60,
180, or 360. With missing/invalid diagnostics it falls back to **25 minutes**
(1,500 seconds). It uses the device diagnostic, not forecast advice.
Missing, unknown, unavailable,
NaN, infinity, expired, or future-dated sources fail closed. State templates
return `none` for nonnumeric input and never fall back to `this.state`.
During normal sleep, the source's retained numeric reading remains usable
only within that freshness window; an explicit unavailable/unknown state
becomes unavailable immediately. No last-good-value cache is introduced.

The verified live diagnostic entity ID is
`sensor.front_yard_snow_depth_sensor_snow_sensor_next_sleep_minutes`,
with value **30.0** after firmware upload. All eight updated state/availability
templates rendered through the actual HA template API, and all four helper
options flows were applied successfully, with confirmed readback update
timestamps **20:30:19.998–20:30:20.014 UTC on 2026-12-03**.
Live helper states were **4.0 in** snow, **32.00787 in** distance,
**3.406 V**, and battery percentage **unavailable**, as expected.
This replaces the earlier recovery helpers' fixed 25-minute limit.

`now()` makes HA reevaluate freshness on its time-template schedule (normally
each minute). The predicate rejects ages over the selected limit at evaluation time;
the visible transition can lag the cutoff until the next scheduled evaluation.
`last_reported` tracks HA reports, not independently verified physical sampling.

## Local regression checks

Requires Python 3, Jinja2 (tested with Jinja2 3.1.6), and PyYAML:

```sh
python3 -m unittest discover -s projects/snow-depth-sensor/home-assistant -p 'test_*.py' -v
```

Tests load and render the **exact JSON templates** and the forecast package's
Jinja policy with HA mocks. All **26 Python tests** passed again after the
verified diagnostic ID correction. They cover forecast validation, adaptive freshness,
finite/nonnumeric input, missing entities/timestamps,
freshness boundaries, unchanged sleeping sources, clock-only expiration, and
snow-depth source coherence. Calibration tests additionally cover atomic
payloads, monotonic IDs, snapshots, expiry and matching results. These are local
regression checks, not HA integration tests.
For the earlier recovery repair, all eight state/availability templates rendered successfully through the live
HA template API, and all four options flows completed on **2026-12-03
19:59:44 UTC**. Live results were snow **4.0 in**, distance **32.2047 in**,
voltage **3.412 V**, and battery percentage **unavailable** (the correct result
for its unknown source, replacing a stale 99.3%).

Independent review found no blocking defects. Local clock-advancement tests
and live template rendering do **not** independently exercise HA's scheduled
minute-boundary expiration or recovery on an unchanged source report; those
remain integration-test limits. No firmware was changed or flashed as part of
this helper repair.
