# Queued snow-sensor calibration

`calibration.yaml` is a separate HA package from forecast `package.yaml`.
Install it under `/config/packages/` with package loading enabled, validate
with HA 2026.12, and restart/reload the affected integrations. This source
change alone is not deployment evidence.

Set `input_number.snow_sensor_known_depth_inches` to a freshly measured depth
directly beneath the sensor, then invoke
`script.snow_sensor_calibrate_known_depth`. It snapshots the helper (later
edits do not alter that request). The helper restores after restart and starts
at zero on first installation; **zero is not a measurement**.

Calibration is **queued, not instant**. HA cannot force a sleeping sensor to
wake. Known-depth requests expire after **one hour**, rather than applying a
human measurement that may have become stale during snowfall. A sensor
sleeping longer than that will reject/expire the request; measure again and
queue while it is awake. The initial 6.5-inch commissioning request should
only be issued after flashing, while held awake for a fresh capture.

Bare-ground calibration queues zero for **eight hours**, spanning a six-hour
sleep. Only use it when the ground beneath the sensor is bare and will remain
clear while queued. Use this explicit-confirmation dashboard button:

```yaml
type: button
name: Calibrate bare ground — NO SNOW ONLY
icon: mdi:alert
tap_action:
  action: perform-action
  perform_action: script.snow_sensor_calibrate_bare_ground
  confirmation:
    text: Only with bare ground directly beneath sensor, remaining clear until its next wake (up to 8 hours). Queue zero-depth calibration?
hold_action:
  action: none
double_tap_action:
  action: none
```

Known-depth button (add the input_number as an editable entities-card row):

```yaml
type: button
name: Queue measured snow depth
tap_action:
  action: perform-action
  perform_action: script.snow_sensor_calibrate_known_depth
  confirmation:
    text: Queue the freshly measured snow depth beneath the sensor? It expires in one hour.
```

The script entity is callable in HA. Dashboard confirmation is a UI guard,
not a server-side restriction on scripts/automations. No unconfirmed template
device button is added. No cancel action is offered: clearing HA's helper
cannot revoke a request the node has already accepted.

## Atomic contract

One serialized writer (`mode: queued`) updates the persistent
`input_text.snow_sensor_calibration_request` in a single action:

```json
{"v":1,"id":"1796320000000","issued":1796320000,"expires":1796323600,"depth":6.5}
```

Payloads are at most 255 characters. IDs are strings representing
`max(now milliseconds, previous request ID + 1)`. Both helpers omit `initial`
so HA restores their states. Latest request replaces the previous pending
request; this is a single-slot mailbox, not a durable multi-request queue.
Do not manually clear/edit the request helper (that also loses its ID
high-water mark). HA never uses its cached raw distance to calibrate.

Firmware must persist the accepted ID, baseline and result, reject stale or
invalid requests, capture fresh distance on-node, apply baseline = distance +
known depth, and republish the persistent result. Expected entities (verify
actual registry IDs after flash):

- `sensor.front_yard_snow_depth_sensor_snow_sensor_ground_baseline`: numeric inches.
- `sensor.front_yard_snow_depth_sensor_snow_sensor_calibration_result`:
  JSON `{"id":"…","status":"applied","baseline":43.5,"distance":37,"at":1796320000}`;
  failures use `failed` or `rejected` with the same ID.
- `sensor.front_yard_snow_depth_sensor_snow_sensor_calibrated_snow_depth`:
  coherently calculated on-node, half-inch rounded, zero-floored depth.

`sensor.snow_sensor_calibration_status` accepts only a matching result ID;
otherwise it reports pending until the request expires. Unknown result or
baseline never implies success or a 36-inch baseline. Matching applied results
remain applied after expiry; expiry is an acceptance deadline, not a rollback.
Clock-driven status can lag until HA's next minute tick.

The Snow Depth options in `helper-options.json` now use the node-derived depth
for both state and freshness. This avoids combining a new baseline with an
old raw distance. The other three helpers and adaptive freshness limits are
unchanged. Install this options change only after the derived entity exists.

## Verification

Local tests require Python 3, Jinja2 and PyYAML:

```sh
python3 -m unittest discover -s projects/snow-depth-sensor/home-assistant -p 'test_*.py' -v
```

Tests render the exact shipped templates with HA globals mocked. They do not
replace HA configuration validation, script execution/serialization checks,
restart restoration, registry-ID verification, or on-device fresh-capture tests.
Current official docs were checked via Context7; its documentation index has
no pinned 2026.12 snapshot, so it served current docs for helpers, queued
scripts, JSON parsing and dashboard action confirmation. Runtime HA 2026.12
validation remains required.
