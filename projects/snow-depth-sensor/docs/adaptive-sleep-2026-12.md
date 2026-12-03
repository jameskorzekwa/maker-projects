# Adaptive sleep — 2026-12-03

## Status and evidence

The owner approved the policy below. Source validation passed **26 Python
tests**, **two native C++ suites**, and independent review with no remaining
blockers. A full local **ESPHome 2026.11.2** build passed; firmware size was
**795,115 bytes**. These established build/test readiness before deployment.

The HA forecast package is installed at
`/config/packages/snow_sensor_schedule.yaml`. `ha core check` passed;
`template.reload` followed by `snow_sensor_refresh_forecast` produced the
confirmed entity
`sensor.front_yard_snow_depth_sensor_forecast_sleep_minutes`, state **360**,
reason **`both_forecasts_clear`**, **12 future hourly slots per provider**,
and `valid_until` approximately **35 minutes** ahead.
The automatic 15-minute refresh was verified at **20:30:00 UTC**, still
**360**, reason **`both_forecasts_clear`**.

**Firmware deployed, 2026-12-03 20:28 UTC.** The real HA Builder build passed
at **13:20:07 -0700**, producing a **795,107-byte** image. OTA completed at
20:28 UTC. The native API connection at **20:28:46.956 UTC** confirmed the
new running build; maintenance mode was off at **20:28:47.103 UTC**.
Fresh measurements were **32.0078735 in** distance, **4.0 in** calculated
snow, and **3.406 V**.

At **20:28:48.533 UTC**, the device reported next sleep **30.0 minutes** and
reason **`local accumulation hold`**. Existing ground snow triggers the
initial cautious hold; this is not evidence of active accumulation. A clean
disconnect followed at **20:28:49.519 UTC**, approximately **2.57 seconds
connected**, not a measurement of the whole awake period.

**Automatic wake verified:** the native API connected at
**20:58:04.102 UTC**, confirming the same **13:20:07 -0700** build.
Fresh raw distance was **32.0866127 in** at **20:58:06 UTC** and voltage
**3.424 V**. The device again selected **30 minutes**, reason
**`local accumulation hold`**, with maintenance off, demonstrating the hold
persisted through deep sleep. Clean disconnect occurred at
**20:58:10.577 UTC**, about **6.5 seconds connected**, not total awake time.
The preceding disconnect-to-connect interval was approximately **29 minutes
15 seconds** despite a configured 30-minute sleep; ESP32 sleep-timer drift
must be allowed for, rather than claiming an exact 30-minute observed interval.

**Calibration follow-up:** the display remained **4.0 in**, calculated from
the **uncalibrated default 36-inch baseline**. James reports **6.5 in actual
snow directly under the sensor**. These readings verify fresh telemetry and
the configured calculation, not accurate physical depth. Calibration is being
implemented separately in worktree `snow-calibration-20261203`; no calibration
change is part of this adaptive deployment record.

Both CI jobs passed on [PR #55](https://github.com/jameskorzekwa/maker-projects/pull/55);
the PR remains unmerged. After correcting the diagnostic entity ID, all
**26 Python tests** passed again. All **eight** updated helper templates
rendered through the live HA template API and all **four** options flows
were applied successfully, with confirmed readback update timestamps
**20:30:19.998–20:30:20.014 UTC**. Live helpers showed
**4.0 in** snow, **32.00787 in** distance, **3.406 V**, and battery percentage
**unavailable**, correctly reflecting the uncalibrated percentage source.
The selected-sleep-plus-15-minute freshness policy is now live.

The prior recovery is separate: [maker-projects PR #54](https://github.com/jameskorzekwa/maker-projects/pull/54)
was merged, with context recorded in merged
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
Snow is present when `36.0 - distance >= 0.5`, using the uncalibrated default
baseline pending the separate calibration follow-up. The valid range is strictly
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

The deployed [helper options](../home-assistant/helper-options.json) use the
device's selected sleep diagnostic plus **15 minutes** as their freshness
limit: 45/75/195/375 minutes. If the diagnostic is absent or not one of the
four allowed values, the limit is **25 minutes**. Missing/nonnumeric sources,
future timestamps, and expired reports fail closed; there is no last-good
cache. HA's scheduled template reevaluation can delay visible expiration
until its next minute tick.

The live helper configuration references
`sensor.front_yard_snow_depth_sensor_snow_sensor_next_sleep_minutes`.
The diagnostic's actual entity ID is now confirmed, reporting **30.0**.
The reason entity,
`sensor.front_yard_snow_depth_sensor_snow_sensor_sleep_reason`,
reported **`local accumulation hold`**. Both forecast and device diagnostic
registration are verified. All four helper payloads now use this confirmed
diagnostic ID and have been applied live, replacing the fixed-25-minute
recovery helper options.

The first scheduled automatic wake completed an observed adaptive sleep/wake
cycle. Live template rendering and helper
application do not independently exercise scheduled minute-boundary
expiration/recovery; that remains an integration-test limit.
No measured battery-life improvement is claimed.
