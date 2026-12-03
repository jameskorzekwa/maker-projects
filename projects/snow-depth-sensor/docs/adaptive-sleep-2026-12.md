# Adaptive sleep — 2026-12-03

## Status and evidence

The owner approved the policy below. Source validation passed **26 Python
tests**, **two native C++ suites**, and independent review with no remaining
blockers. A full local **ESPHome 2026.11.2** build passed; firmware size was
**795,115 bytes**. These results establish candidate build/test readiness.

The HA forecast package is installed at
`/config/packages/snow_sensor_schedule.yaml`. `ha core check` passed;
`template.reload` followed by `snow_sensor_refresh_forecast` produced the
confirmed entity
`sensor.front_yard_snow_depth_sensor_forecast_sleep_minutes`, state **360**,
reason **`both_forecasts_clear`**, **12 future hourly slots per provider**,
and `valid_until` approximately **35 minutes** ahead.

**Firmware upload is pending.** HA Builder compilation is running at this
record's handoff; its completion and an upload are not established by the
local build. Adaptive device behavior, its new diagnostic entity IDs, and
installation of the adaptive helper options remain pending live verification.

The prior recovery is separate: [maker-projects PR #54](https://github.com/jameskorzekwa/maker-projects/pull/54)
was merged, with context recorded in
[agent-config PR #297](https://github.com/jameskorzekwa/agent-config/pull/297).
A subsequent normal wake confirmed fresh **32.0866 in** distance,
**4.0 in** calculated snow, and **3.398 V**. This verifies measurement
recovery with the existing 36-inch baseline, not adaptive firmware deployment
or a new bare-ground calibration.

## Owner-approved decision policy

- **Six hours (360 minutes):** both hourly forecasts are usable and clear,
  and a valid local measurement shows less than 0.5 inch of snow.
- **Three hours (180 minutes):** fallback for missing/invalid distance,
  unavailable/expired forecast advice, or stable existing snow with clear
  forecasts after its local hold expires.
- **One hour (60 minutes):** either provider predicts snow risk in the next
  12 hours: `snowy`/`snowy-rainy`, or positive precipitation at or below 38 °F.
- **30 minutes:** local accumulation hold, or fresh current
  `snowy`/`snowy-rainy` weather. A missing valid distance still forces the
  three-hour fallback and does not consume the retained local hold.

Local accumulation takes priority over unavailable advice. With valid local
distance and no hold, current snow/risk advice takes priority over stable
existing snow. HA advice alone does not set the device's final interval.

HA refreshes both providers every 15 minutes, at startup, and on the refresh
event. Six-hour advice requires both available weather entities reported
within three hours and complete, well-formed next-12-hour coverage. Fresh
current snow also requires a non-future report no older than three hours;
stale current snow does not perpetually renew fast mode. Forecast risk remains
conservative even if its provider is stale or another field is malformed.
See [forecast policy details](../home-assistant/FORECAST.md).

**Accepted blind window:** both forecasts can miss snow. Once the device
enters six-hour deep sleep, a later HA forecast change cannot wake it; new
snow may remain unobserved for up to six hours. Three-hour fallback also
trades detection latency for battery life. Provider receipt freshness and
coverage do not establish the age of the underlying weather model.

## Unrounded local depth and hold

[`sleep_policy.h`](../esphome/sleep_policy.h) consumes one valid filtered
distance per wake, in inches, before HA's nearest-half-inch display rounding.
Snow is present when `36.0 - distance >= 0.5`. The valid range is strictly
greater than 300 mm and strictly less than 5000 mm.

The saved distance reference is retained between small increases in snow
depth. A cumulative decrease in distance of at least **0.5 inch**, with snow
present, updates the reference and resets the hold to **four cycles**.
Thus two successive 0.25-inch increases count; comparing only adjacent wakes
would incorrectly miss them. Melting raises the reference so subsequent new
snow can trigger another hold.

The triggering wake selects 30 minutes with hold count 4. Unchanged valid
snow observations then decrement it to 3, 2, and 1, each selecting 30 minutes;
the next decrements to 0 and permits the forecast/stable-snow decision.
Further accumulation restarts the hold. No snow clears it. Missing/invalid
distance leaves the saved reference and hold untouched.

On first observation without a valid saved reference, existing snow starts
the four-cycle hold conservatively. Afterward, retained old snow is not
continually treated as new accumulation: stable snow settles to three hours
when forecasts are clear, rather than keeping 30-minute wakes forever.

## Exact persistence and wake integration

The YAML restores only these adaptive-policy primitive globals:

- `snow_reference_inches`: `float`, `restore_value: true`, initial `0`.
- `snow_hold_cycles`: `uint8_t`, `restore_value: true`, initial `0`.

`next_sleep_minutes` is `uint16_t`, **not restored**, initial `180`.
The custom `SleepPolicy` object and forecast receipt/expiry fields are
per-boot memory, not persisted custom structs. Each boot must receive both
forecast minutes and `valid_until`, plus a valid HA clock, before advice can
authorize an interval. Accepted minutes are exactly 30, 60, 180, or 360;
expiry must be more than 129 seconds ahead and no more than one hour ahead.
The 129-second margin covers float epoch rounding and the send grace.

Changed primitive values are assigned only when they differ.
`preferences.flash_write_interval: 0s` requests prompt preference writes;
clean shutdown also flushes preferences. This is not a claim of zero flash
writes: OTA-mode restoration and other components can write preferences too.

The existing measurement-driven wake policy remains the entry guard. The
device publishes **Snow Sensor Next Sleep Minutes** and **Snow Sensor Sleep
Reason**, allows one second for transmission, rechecks OTA/maintenance/recovery
guards, then enters the selected sleep. The grace is not an HA delivery
acknowledgment. The restored OTA-mode switch remains separate from the
adaptive-policy globals.

## Helper freshness and remaining live verification

The candidate [helper options](../home-assistant/helper-options.json) use the
device's selected sleep diagnostic plus **15 minutes** as their freshness
limit: 45/75/195/375 minutes. If the diagnostic is absent or not one of the
four allowed values, the limit is **25 minutes**. Missing/nonnumeric sources,
future timestamps, and expired reports fail closed; there is no last-good
cache. HA's scheduled template reevaluation can delay visible expiration
until its next minute tick.

The candidate references
`sensor.snow_depth_sensor_snow_sensor_next_sleep_minutes`.
**That new diagnostic's actual entity ID remains pending live verification**;
the existing forecast entity ID above has already been confirmed. After
upload, confirm the diagnostic registration and selected interval/reason,
then reconcile and apply helper options against that real ID. The earlier
fixed-25-minute recovery helper installation does not prove installation of
these adaptive options.

Still unverified: completed HA Builder build, firmware upload/running build
identity, fresh post-upload measurements and diagnostics, an observed
adaptive sleep/wake cycle, and live helper expiration/recovery behavior.
No measured battery-life improvement is claimed.
