# Adaptive forecast sleep package

`package.yaml` creates exactly one triggered-template sensor:

- Name: **Front Yard Snow Depth Sensor Forecast Sleep Minutes**
- Unique ID: `snow_sensor_forecast_sleep_minutes`
- Expected entity: `sensor.front_yard_snow_depth_sensor_forecast_sleep_minutes`
- Unit: `min`
- Attributes: `valid_until` (Unix epoch seconds, fetch completion + 35 minutes),
  `fetched_at` (Unix epoch seconds), `reason`, and `weather_sources` (per-source
  status, usability, risk, unique future-hour count, freshness and temperature unit).

Refreshes every 15 minutes, at HA startup, and on the
`snow_sensor_refresh_forecast` event. Refresh does not depend on the sleeping
ESPHome sensor. Each run resets both response variables, then independently
calls the read-only `weather.get_forecasts` action with `type: hourly` for
`weather.forecast_home` (Met.no) and `weather.home` (Open-Meteo).
Each action has `continue_on_error: true`, allowing the other provider to work.

## Policy

- **30 minutes:** either fresh current weather condition is `snowy` or `snowy-rainy`.
- **60 minutes:** either provider forecasts `snowy` / `snowy-rainy`, or positive
  precipitation with temperature **at or below 38 °F**, in the next 12 hours.
- **360 minutes:** both responses are usable and neither forecasts risk.
- **180 minutes:** all remaining cases (including failed/empty responses).

Risk wins even if its source is stale or another field/source is malformed.
The current-snow signal requires a report no more than three hours old and
not future-dated; stale current conditions cannot indefinitely renew fast mode.
Forecast dates at or before now and beyond 12 hours do not trigger risk.
Temperature uses each weather entity's `temperature_unit` (°F/F or °C/C);
precipitation's positive/nonpositive test works for both inches and millimeters.
No daily forecast is substituted for hourly coverage.

To authorize six hours, **both** sources need a currently available weather
entity reported within the past three hours (`last_reported`, not
`last_changed`), a known temperature unit, and a well-formed hourly forecast:

- At least 12 unique future entries in the next 12 hours.
- First entry no later than one hour ahead; last at least 11 hours ahead.
- No gaps larger than one hour or duplicate timestamps within that window.
- Timezone-aware ISO datetime strings; finite temperature and precipitation
  values, nonnegative precipitation, and recognized weather conditions.
- A malformed row/datetime rejects the source; entries with valid timestamps
  outside the window do not affect coverage or risk.

This checks receipt/entity age and forecast coverage; neither provider exposes
a model-generation timestamp here. A recently reported entity cannot prove the
underlying weather model was newly generated. Both forecasts can miss snow.
The firmware independently rejects expired advice and caps sleep at 180 minutes
for existing snow, or 30 minutes for local accumulation.

## Deployment handoff

The home configuration already has
`homeassistant.packages: !include_dir_named packages`.
Install **only** `package.yaml` as
`/config/packages/snow_sensor_schedule.yaml`; do not replace the existing
`template:` configuration or existing UI helpers. No custom-template files,
new integration, or purchases are needed.

After configuration validation, invoke `template.reload`, then fire event
`snow_sensor_refresh_forecast` with empty event data. This explicitly computes
the initial result without restarting HA or waiting for a quarter-hour tick.
Verify the expected entity exists without a numeric suffix, its state is one
of `30`, `60`, `180`, `360`, and `valid_until` is approximately 35 minutes ahead
of HA's clock. Inspect `reason` and `weather_sources` to explain the decision.
Do not enable firmware advice consumption until this entity ID is confirmed.

This source change does not itself install, reload, or fire anything on HA.

## Standalone verification

Dependencies: Python 3, Jinja2, PyYAML (install into a development virtualenv
if absent). From the repository root:

```sh
python3 -m unittest discover -s projects/snow-depth-sensor/home-assistant -p test_forecast_package.py -v
```

The tests extract and render the **exact Jinja policy from `package.yaml`** in
a sandbox with deterministic HA helper mocks, and render its sensor output
templates. There is no duplicate Python implementation of the decision policy.
They cover both sources, precipitation/temperature boundaries and conversion,
failures, malformed/nonfinite data, stale weather, sparse/duplicate coverage,
timezones, horizon boundaries, and next-day-only forecasts. These local tests
do not replace HA configuration validation or a live post-reload state check.

Syntax references checked against current Home Assistant documentation:
[triggered templates](https://www.home-assistant.io/integrations/template/),
[weather forecast action](https://www.home-assistant.io/integrations/weather/),
[script error handling](https://www.home-assistant.io/docs/scripts/#continuing-on-error),
and [template helpers](https://www.home-assistant.io/docs/configuration/templating/).
