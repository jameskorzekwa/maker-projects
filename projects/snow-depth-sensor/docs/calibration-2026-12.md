# Snow calibration — December 3, 2026 checkpoint

## Measurement and scope

James measured **6.5 inches directly beneath the sensor**. The deployed
adaptive firmware initially used the uncalibrated **36-inch** default: roughly
**32 inches** raw distance yielded the displayed **4.0 inches**. Recovery and
adaptive sleep verification do not establish physical depth accuracy.

Commissioning used the measured depth and a **fresh on-node capture**,
producing a **38.5866165-inch baseline**, not a static 38.5-inch baseline
calculated from old HA data. Future requests require a reference still current
at capture. No bare-ground calibration may be exercised while snow is present.

## Implemented source contract

- HA snapshots the known-depth helper into one atomic JSON request in
  `input_text.snow_sensor_calibration_request`. Helpers restore across HA
  restarts. A serialized writer assigns monotonic string IDs; this is a
  latest-request mailbox, not a durable queue of all requests.
- Known-depth requests expire after **one hour**; explicit bare-ground
  requests use zero and expire after **eight hours**. HA cannot wake the
  sleeping node. **Pending does not mean applied.**
- Acceptance discards previous frames and starts a new three-second sensor
  warm-up and **12-second request-relative budget**. Five valid new frames
  supply a median; stale distance, invalid clock/time, expired requests, and
  out-of-range data cannot produce a successful calibration.
- The node computes `baseline = fresh distance + known depth`. It persists
  one versioned/checksummed record under NVS namespace `snow_cal`, key
  `record_v1`: write, commit, close, reopen read-only, verify. Only then does
  it update the active baseline and acknowledge applied. This is independent
  of unrelated ESPHome preference writes.
- A valid record restores baseline and successful result after reboot;
  duplicate successful requests replay the result. Failed readback after a
  successful commit is not acknowledged in that attempt, although reboot
  can restore the durable record.
- Raw distance and derived snow use the same fresh median. Snow is rounded
  to half inches and floored at zero. HA's installed Snow Depth helper uses
  this coherent node-derived entity for both value and freshness.
- Local scheduling uses the persistent baseline too. Explicit calibration
  rebases the accumulation reference and clears the local hold rather than
  treating a baseline correction as new accumulation.

Implementation: [`calibration_policy.h`](../esphome/calibration_policy.h),
[`wake_policy.h`](../esphome/wake_policy.h),
[`production YAML`](../esphome/snow-depth-sensor-mb7389-production.yaml),
and [`HA contract`](../home-assistant/CALIBRATION.md).

## Installation and verification checkpoint

- **HA package installed:** configuration checking passed; `input_number`,
  `input_text`, `script`, and `template` reloads succeeded. The initial idle
  state was followed by the successful request recorded below.
- **Controls installed:** two explicit-confirmation buttons on
  **Weather → Snow Sensor**, backed by
  [`calibration-view.yaml`](../home-assistant/calibration-view.yaml).
  WebSocket save/readback verified the appended view and unchanged existing
  views. One queues known depth; the other is strictly for bare ground. Confirmation
  is a dashboard guard, not a restriction on direct script calls.
- **Firmware uploaded:** the original **808,447-byte** build was superseded
  after NVS/timing review fixes. The full fixed local build passed at
  **807,995 bytes**, and the real HA build passed at **807,987 bytes**,
  compile identity **14:08:49 -0700**, **ESPHome 2026.11.2**.
  Fixed review is approved. OTA succeeded at **21:27–21:28 UTC**.
- **Local checks:** 34 Python tests and three native C++ suites passed.
  Native regressions cover fresh-frame requirements, persistence failure/
  restore, replay, timeout after long maintenance, rollover, and scheduler
  rebase. Bare-ground behavior has unit regression coverage only.
- **Reboot persistence observed:** identical-image reupload succeeded and
  fresh post-reboot measurement retained the baseline/result, detailed below.
  Maintenance is off and the node returned to its intended three-hour sleep.
- **Still unverified:** power-cut persistence, the next three-hour automatic
  wake, and independent physical depth accuracy. No actual bare-ground test
  or bare-ground browser click was performed while snow is present.

## Live known-depth result

The parent session set the known-depth helper to **6.5** and invoked the
known-depth script. HA queued:

```json
{"v":1,"id":"1796333295239","issued":1796333295,"expires":1796336895,"depth":6.5}
```

The node applied its fresh five-frame calibration at **21:28:19.212 UTC**:

```json
{"id":"1796333295239","status":"applied","baseline":38.5866,"distance":32.0866,"at":1796333299}
```

The numeric baseline was **38.5866165 in**, derived snow **6.5 in**, and HA
calibration status **applied**. All three entity IDs matched
[the contract](../home-assistant/CALIBRATION.md). Live helper templates
rendered **6.5** and **True** before switching the main Snow Depth helper to
the coherent node source. Its **6.5-inch** state was confirmed at
**21:28:45.254 UTC**. Matching the supplied calibration reference does not
independently establish accuracy at other depths or after environmental changes.

## Reboot and return to sleep

The identical firmware image was successfully reuploaded. Native DeviceInfo
connected at **21:29:21.925 UTC** with the new **14:08:49** build identity.
Fresh post-reboot distance was **32.125984 in at 21:29:06.305 UTC** and voltage
was **3.412 V**. Derived and main snow remained **6.5 in**; the baseline
remained **38.5866165 in**, and the successful result retained request ID
**`1796333295239`** and sample timestamp **`1796333299`**.

The fresh measurement with unchanged calibration across reboot supports
persisted baseline restoration without replaying calibration. HA suppressed
identical baseline/result states, leaving their `last_reported` timestamps
unchanged; those timestamps are not evidence of new HA reports. This was a
reupload/reboot check, **not a power-cut test**.

Maintenance was turned off at **21:29:22.028 UTC**. The node selected
**180 minutes / `stable existing snow` at 21:29:22.029 UTC** and disconnected
cleanly at **21:29:23.099 UTC**. Its **1.21-second API-connected interval**
does not measure the whole wake. It is back asleep for the intended three
hours; the subsequent automatic wake has **not** been measured.

## Related history

Adaptive PR **#55** is merged: head `88d2afa`, merge `7388387`.
Agent-config PR **#299** is merged at `49089a6`. Earlier records describing
those changes as unmerged are historical checkpoints, not their current
status. Calibration **PR #56 is published but unmerged**, with CI verification
pending. The [adaptive record](adaptive-sleep-2026-12.md) retains its original
deployment evidence; the calibration deployment and remaining reboot
verification are recorded separately here.
