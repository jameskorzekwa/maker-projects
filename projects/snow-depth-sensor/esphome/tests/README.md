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

Run `calibration_policy_test.cpp` with the same native flags as well.

For ESPHome validation/builds, use ESPHome 2026.11.2 and copy the production
YAML, **all three headers** (`wake_policy.h`, `sleep_policy.h`,
`calibration_policy.h`), and `secrets.example.yaml` into an isolated build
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

Battery regression cases also cover immediate first filtered-batch eligibility,
invalid batches, 30-second maintenance reporting, entry/exit and reentry,
unchanged normal one-report readiness, next-boot reset, and timer rollover.
The production YAML gates **after** the existing five-sample median: ADC
sampling remains 250ms, and each candidate batch replaces all five samples.
Only reports are suppressed, so toggling maintenance cannot leave a partly
filled old batch to publish on reentry. Normal mode still publishes just its
first valid batch; the median continues processing until sleep. Maintenance
reports no faster than 30 seconds, normally within one additional 1.25s batch.
Periodic reports do not extend normal sleep grace on maintenance exit.

The production YAML wiring guard requires Python 3 and PyYAML:

```sh
python3 -m unittest discover -s projects/snow-depth-sensor/esphome/tests -p 'test_*.py' -v
```

It rejects a gate before the median, altered five-sample batching or sampling
cadence, and a disconnected policy gate. It reads only the committed YAML;
`!secret` references are treated as strings, never resolved.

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

The node's unrounded filtered distance remains inches, with the persisted calibrated
baseline (legacy default 36 inches before calibration). Snow at least 0.5 inches caps clear-forecast sleep at 180 minutes.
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

## Calibration

The internal HA text sensor receives `input_text.snow_sensor_calibration_request`:
`{"v":1,"id":"1796320000000","issued":1796320000,"expires":1796348800,"depth":6.5}`.
Payload limit is 255 bytes; IDs are nonzero decimal uint64 strings, epochs are
uint32 JSON integers, validity is at most eight hours, and depth is finite
0–120 inches (zero means bare ground). Only this-boot HA state is considered;
HA clock synchronization and text reception may occur in either order.

An accepted request resets the median buffer, powers the sensor and waits a
fresh three-second warm-up and five valid frames. The 300/5000 mm sensor clamp
boundaries remain excluded. Sampling times out 12 seconds after acceptance;
normal startup remains bounded below approximately 45 seconds, with existing
OTA/maintenance guards retained. Requests accepted during a long hold still get
that bounded request-relative budget on release, with explicit timeout failure.
Rejected requests do not extend wake time. One calibration attempt per boot
prevents repeated requests extending awake time or resetting the scheduler.

The baseline is fresh median distance plus supplied depth, bounded to the physical
maximum 5000/25.4 inches. Baseline, successful request ID, distance, epoch, schema
and checksum are stored as one NVS blob in dedicated namespace `snow_cal`,
key `record_v1`. Success requires `nvs_set_blob`, `nvs_commit`, and exact validated
readback through a newly opened read-only handle. The ESPHome global preference
queue is not used, so unrelated preference failures cannot invalidate calibration.
Write, commit or readback errors report failure; if the record actually reached
NVS despite an indeterminate error, the next boot recovers the complete record
and republishes its applied result.
No failed/rejected result overwrites the previous successful record.

`Snow Sensor Calibration Result` republishes the persisted successful JSON on
boot and replay. `Snow Sensor Ground Baseline` reports inches. Only fresh current
boot samples produce `Snow Sensor Calibrated Snow Depth`, rounded to half an inch
and floored at zero. On calibration the scheduler rebases to that same fresh
distance with zero hold, retaining its same-boot sampling guard.

Native calibration tests cover fresh-frame isolation, known snow/bare ground,
expiry, IDs, replay/reboot, schema/checksum corruption, finite/range validation,
failed persistence, isolated NVS adapter commit/readback failures and reboot,
late-maintenance timeout, timer rollover and scheduler rebase. Platform JSON parsing and NVS
atomicity still require ESPHome build/device integration verification.
