# Wake and adaptive-sleep regression checks

From the repository root, compile and run the production policy's native tests:

```sh
g++ -std=c++17 -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -g \
  projects/snow-depth-sensor/esphome/tests/wake_policy_test.cpp \
  -o /srv/opencode-data/jkorzekwa/opencode/tmp/opencode/snow-wake-policy-test
/srv/opencode-data/jkorzekwa/opencode/tmp/opencode/snow-wake-policy-test
g++ -std=c++17 -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -g \
  projects/snow-depth-sensor/esphome/tests/sleep_policy_test.cpp \
  -o /srv/opencode-data/jkorzekwa/opencode/tmp/opencode/snow-sleep-policy-test
/srv/opencode-data/jkorzekwa/opencode/tmp/opencode/snow-sleep-policy-test
git diff --check
```

For ESPHome validation/builds, use ESPHome 2026.11.0 and copy the production
YAML, `wake_policy.h`, `sleep_policy.h`, and `secrets.example.yaml` into an isolated build
directory, naming the example `secrets.yaml` there. Run:

```sh
esphome config snow-depth-sensor-mb7389-production.yaml
esphome compile snow-depth-sensor-mb7389-production.yaml
```

The example's API key is a publicly known, nonzero dummy (32 bytes of `0x01`).
ESPHome rejects the former all-zero key as reserved. The dummy enables
reproducible validation; **never deploy firmware built with example secrets**.
Use securely supplied real secrets only for an owner-authorized deployment.

Native tests execute the same wake policy included by the firmware. They cover
settling/range acceptance, readiness and grace timing, missing measurements,
offline/late connections, reconnects, maintenance and OTA overrides, recovery,
and timer rollover. ESPHome validation/build checks integration separately;
neither establishes hardware power consumption, telemetry delivery, sensor
accuracy, or flash persistence on the actual device.

## Adaptive policy and HA interface

The node imports numeric
`sensor.front_yard_snow_depth_sensor_forecast_sleep_minutes` and its numeric
`valid_until` epoch-seconds attribute. Both must arrive this boot, the HA time
must be valid, the recommendation must be exactly 30/60/180/360, and all numbers
must be finite. Expiry must be more than 129 seconds ahead and at most one hour
ahead. The conservative lower bound covers float32 epoch rounding (128-second
spacing) plus the one-second diagnostic transmission grace; HA supplies a
35-minute validity window. Missing/invalid forecast yields a 180-minute baseline.
Forecast reception never extends the existing 30-second failed-wake deadline.

The node's unrounded filtered distance remains inches, with the existing 36-inch
baseline. Snow at least 0.5 inches caps clear-forecast sleep at 180 minutes.
A cumulative distance fall of at least 0.5 inches against a retained reference
selects 30-minute sleep for four valid reading cycles, renewed by another
cumulative 0.5 inches. The first-ever valid sample with snow starts that hold
cautiously. Local accumulation overrides even the forecast's fallback baseline.
Snowmelt raises the reference; reaching less than 0.5 inches clears the hold.
Only the reference and small hold counter are restored; invalid/missing ranges
do not change either, and missing range selects 180 minutes. Each boot processes
at most one normal filtered sample, so OTA callbacks cannot exhaust the hold.

`Snow Sensor Next Sleep Minutes` and `Snow Sensor Sleep Reason` are published
before a one-second grace. Script single mode prevents overlapping delays.
The original WakePolicy is checked again after that delay before the only manual
sleep entry; maintenance, an active upload, and post-upload recovery still win.
Without maintenance/upload/recovery the failed-wake bound is approximately
31 seconds plus setup/teardown. Diagnostics offer transmission opportunity,
not guaranteed receipt.

Adaptive tests execute the production header, simulate deep-sleep restoration
using primitive memory, and cover cumulative quarter-inch steps, renewal, initial
snow, stable snow, melt, invalid/missing range, once-per-boot sampling, forecast
reception flags, allowed values, clock validity, TTL rounding/expiry/future bounds,
and the post-delay OTA guard. A full ESPHome compile and actual device persistence
verification remain separate checks.
