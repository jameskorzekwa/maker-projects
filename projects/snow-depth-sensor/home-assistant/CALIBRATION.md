# Queued snow-sensor calibration

`calibration.yaml` is a separate HA package from forecast `package.yaml`.
At the December 3 checkpoint it is installed under `/config/packages/`;
HA configuration checking passed and `input_number`, `input_text`, `script`,
and `template` reloads succeeded. Calibration OTA succeeded at 21:27–21:28 UTC;
the 6.5-inch request applied at **21:28:19.212 UTC**. The two confirmed controls
in [`calibration-view.yaml`](calibration-view.yaml) are installed on
**Weather → Snow Sensor**, verified by WebSocket save/readback with existing
views unchanged. Identical-image reupload/reboot retained calibration with a
fresh measurement; maintenance is off and 180-minute stable-snow sleep was
selected. See the
[checkpoint record](../docs/calibration-2026-12.md).

Set `input_number.snow_sensor_known_depth_inches` to a freshly measured depth
directly beneath the sensor, then invoke
`script.snow_sensor_calibrate_known_depth`. It snapshots the helper (later
edits do not alter that request). The helper restores after restart and starts
at zero on first installation; **zero is not a measurement**.

Calibration is **queued, not instant**. HA cannot force a sleeping sensor to
wake. Known-depth requests expire after **one hour**, rather than applying a
human measurement that may have become stale during snowfall. A sensor
sleeping longer than that will reject/expire the request; measure again and
queue while it is awake. The initial 6.5-inch commissioning request was
issued after flashing, while held awake for a fresh capture.
James measured that 6.5 inches **directly beneath the sensor**. The previous
36-inch default baseline and roughly 32-inch raw distance explain the old
4-inch display; they do not justify hard-coding 38.5 inches. Confirm the
reference is still current when commissioning.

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

The deployed firmware discards pre-acceptance frames, powers the sensor,
waits through a new three-second warm-up, and takes the median of **five fresh
valid frames**. Its **12-second sampling budget starts at acceptance**, even
after a long maintenance hold; expiry and clock validity are checked again
before applying. Invalid/clamped frames cannot supply a calibration.

It computes `baseline = fresh distance + known depth`, then writes one
versioned, checksummed NVS blob in namespace **`snow_cal`**, key **`record_v1`**.
The sequence is write, explicit commit, close the writer, reopen read-only,
and verify the record. Only verified persistence updates the in-memory
baseline and publishes applied. This is independent of unrelated ESPHome
preference writes. A successful record retains its ID, distance, baseline,
and timestamp across reboot; replay republishes its result without another
calibration. Failed/rejected results are not persisted as successful records.
A committed write with failed readback is not acknowledged at that time;
a later reboot can restore the valid durable record.

The same fresh median produces raw and half-inch-rounded, zero-floored
derived snow depth. The restored/applied baseline also feeds local scheduling.
Successful calibration explicitly rebases the accumulation reference and
clears its hold, so a baseline correction does not create false accumulation.
The three expected entity IDs below were confirmed after upload:

- `sensor.front_yard_snow_depth_sensor_snow_sensor_ground_baseline`: numeric inches.
- `sensor.front_yard_snow_depth_sensor_snow_sensor_calibration_result`:
  JSON `{"id":"…","status":"applied","baseline":43.5,"distance":37,"at":1796320000}`;
  failures use `failed` or `rejected` with the same ID.
- `sensor.front_yard_snow_depth_sensor_snow_sensor_calibrated_snow_depth`:
  coherently calculated on-node, half-inch rounded, zero-floored depth.

`sensor.snow_sensor_calibration_status` accepts only a matching result ID;
otherwise it reports pending until the request expires. **Pending is not
applied.** Unknown result or
baseline never implies success or a 36-inch baseline. Matching applied results
remain applied after expiry; expiry is an acceptance deadline, not a rollback.
Clock-driven status can lag until HA's next minute tick.

The Snow Depth options in `helper-options.json` now use the node-derived depth
for both state and freshness. This avoids combining a new baseline with an
old raw distance. The other three helpers and adaptive freshness limits are
unchanged. This options change was installed after confirming the derived
entity and rendering the live templates as `6.5` / `True`. The main Snow
Depth helper confirmed 6.5 inches at **21:28:45.254 UTC**.

## Applied request

HA queued this atomic payload after setting the known-depth helper to 6.5:

```json
{"v":1,"id":"1796333295239","issued":1796333295,"expires":1796336895,"depth":6.5}
```

Fresh five-frame capture produced this node result at **21:28:19.212 UTC**:

```json
{"id":"1796333295239","status":"applied","baseline":38.5866,"distance":32.0866,"at":1796333299}
```

The numeric baseline entity reported **38.5866165 inches**, the derived
entity **6.5 inches**, and HA calibration status **applied**. These establish
application and coherent reporting, not independent physical accuracy.
Identical-image reupload succeeded. Native DeviceInfo connected at
**21:29:21.925 UTC**, identifying build **14:08:49**. Post-reboot distance
**32.125984 in at 21:29:06.305 UTC** and **3.412 V** were fresh, while derived
and main snow remained **6.5 in**, baseline **38.5866165 in**, and the applied
ID/sample timestamp remained **`1796333295239` / `1796333299`**. This supports
baseline persistence without replaying calibration. HA suppressed identical
states and retained old `last_reported` values; no fresh baseline/result HA
report timestamp is claimed. This was not a power-cut test.

Maintenance was disabled at **21:29:22.028 UTC**. The node selected
**180 minutes**, reason **`stable existing snow`**, at **21:29:22.029 UTC**,
then disconnected cleanly at **21:29:23.099 UTC**. The observed **1.21-second
API-connected interval is not the whole awake duration**. The sensor returned
to its intended three-hour sleep; a subsequent three-hour automatic wake has
not been observed.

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
scripts, JSON parsing and dashboard action confirmation. HA configuration
checking and integration reloads have since passed. The checkpoint reports
34 Python tests and three native C++ suites passing; NVS/timing review fixes
are approved. The original 808,447-byte build was superseded by a passing
**807,995-byte fixed local build** and **807,987-byte HA build**, compiled
**14:08:49 -0700 with ESPHome 2026.11.2**, then successfully uploaded.
PR #56 is published but unmerged, with CI verification pending.
No independent physical accuracy validation or actual bare-ground calibration
test has occurred. The bare-ground button was not browser-clicked;
bare-ground coverage remains unit regression only while snow is present.
