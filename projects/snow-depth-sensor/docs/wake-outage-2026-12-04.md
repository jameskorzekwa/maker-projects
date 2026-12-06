# December 4 missed wakes — investigation open

## Observed, not inferred

- Merged/deployed calibration configuration and all three policy headers matched
  `72b86df` on December 5 (credential lines excluded from the YAML comparison).
- Normal three-hour wakes occurred December 4 at approximately 00:23, 03:20,
  and 06:16 UTC. Reported voltage fell from 3.412 V at December 3 21:30 UTC
  to 3.372, 3.256, and 3.118 V at those successive wakes.
- Last raw distance report: December 4 06:16:55 UTC. UniFi independently
  recorded the device last seen at 06:16:57 UTC. It did not merely lose the
  derived snow-depth timestamp.
- The displayed helper became unavailable at 09:32 UTC, correctly enforcing
  the selected 180-minute interval plus 15-minute grace. The Weather app
  intentionally hid that expired reading.
- James confirmed the previously repaired main-board wire remained connected.
  He power-cycled the device; fresh reporting returned December 5 02:36 UTC,
  with voltage 3.478 V, distance 35.8661423 in, and calibrated snow depth 2.5 in.
- The persisted baseline remained 38.5866165 in. The unrounded difference was
  2.7204742 in, rounded to the configured half-inch resolution. James rechecked
  directly beneath the sensor and confirmed approximately 2.5 in. No
  recalibration was performed.
- The recovered firmware selected 60 minutes, `forecast snow risk`, with
  maintenance off. At 03:05 UTC the running Weather app's `/api/ha/snow`
  returned HTTP 200, `Cache-Control: no-store`, `{"depth":2.5,"unit":"in"}`.
- Charging history showed `off` after December 4 00:23 UTC; charge complete
  remained `off`. No daytime wake telemetry exists, so these held states
  cannot establish whether daytime charging occurred.

## What the audit does and does not establish

No confirmed sleep-timer arithmetic or policy defect was found. The ordinary
awake deadline is bounded; interval conversion fits its integer widths.
Calibration, accumulated-snow state, and maintenance behavior were inspected.
Three sanitizer-enabled native policy suites and all 34 HA Python tests passed.

Low voltage, a supply cutoff, a reset loop, or a firmware/driver stall remain
hypotheses. The higher voltage after a power cycle does not by itself prove
either a software hang or a depleted battery. No physical rail measurement,
sleep-current measurement, or serial log from the failed period exists.
The ADC's absolute accuracy is not independently established here.

ESPHome's recovery safe mode is a potential weakness for a battery node:
after repeated failed boots it can run the radio without the application's
deep-sleep policy. This possibility is not evidence that safe mode occurred.
No speculative voltage threshold or brownout-recovery policy is deployed.

## Diagnostic-only change

Add the standard ESPHome debug reset-reason entity and a numeric wakeup-cause
entity, published once at boot (4 means timer wake on this ESP32). Preserve
WARN logging, all sleep intervals, calibration, measurement acquisition, and
maintenance controls. These diagnose **the current boot only**; a later
power cycle can erase the useful explanation of an earlier failure.
An offline or entirely missed wake produces no diagnostic sample.
The debug component adds a shutdown-source preference: each sleep compares
the saved value and only writes NVS when it changes. Independent code review
found no blocker; the subsequent clean shutdown/timer wake was observed below.
Long-term NVS-write behavior was not characterized.

This change is instrumentation, **not a demonstrated fix**. Local ESPHome
2026.11.2 compilation passed with dummy credentials (810,959-byte application).
Deployment and subsequent automatic-wake evidence are recorded separately below.
The incident must not be closed merely because an OTA or manual reboot succeeds.

## December 5 natural wake before diagnostic upload

At 03:35:55 UTC the original firmware reconnected on its selected 60-minute
schedule, approximately 59m12s after its previous final report. The observation
first caught the boot-time `unknown` state, **not** a valid measurement; the
subsequent actual measurement at 03:35:56 was 36.2992134 in, voltage 3.458 V,
and calibrated depth 2.5 in. Baseline and calibration result were unchanged.
Maintenance was enabled at 03:35:55 for diagnostic OTA, after the natural
wake, so this verifies a scheduled wake but not an uninterrupted return to
sleep. Production diagnostic compilation also passed (810,951 bytes,
build identity `2026-12-04 20:08:15 -0700`).

## Diagnostic deployment

OTA succeeded December 5 around 03:36 UTC. Native API `device_info` verified
ESPHome 2026.11.2 and the exact build identity above. HA received wakeup cause
0 and `software via esp_restart`, correctly identifying the OTA-induced
software reboot, not a timer wake or the historical outage. Fresh distance was
36.2992134 in, voltage 3.424 V; the same baseline, calibration record and 2.5 in
depth survived.

Maintenance was switched off at 03:36:28 UTC. The node published 60 minutes /
`forecast snow risk` and cleanly disconnected at 03:36:29.803 UTC (1.25 seconds
after the read-only verifier connected; **not** total awake duration).
The verifier did not subscribe to sensor states or satisfy the firmware's HA
subscription gate. The subsequent natural timer wake is recorded below.

## Verified natural timer wake after deployment

December 5 04:34:46 UTC: native API connected automatically. HA received
wakeup cause **4** and reset reason **`exiting deep sleep mode`**. Fresh distance
was 36.1417313 in, snow depth 2.5 in, and voltage 3.422 V. Baseline and
calibration result remained unchanged. Maintenance stayed off. The node selected
60 minutes / `forecast snow risk` and cleanly disconnected at 04:34:52.872 UTC,
after 6.72 seconds connected. The verifier did not subscribe to states.
At 04:34:57 UTC Weather App `/api/ha/snow` again returned HTTP 200/no-store
with `{"depth":2.5,"unit":"in"}`.

This verifies one complete diagnostic-firmware sleep/wake/report/sleep cycle,
plus the preceding original-firmware natural wake. It does **not** reproduce
or repair the December 4 failure. No historical reset log survived the owner's
power cycle; the outage remains unresolved.

The next discriminating physical check is an independent battery-voltage
measurement to validate the ADC evidence. If it fails again, capture the
battery and regulated supply rails **before** another power cycle (one
owner-guided measurement at a time). Do not infer a definitive battery fault
or firmware hang from a successful reboot. Longer unattended monitoring can
detect recurrence but cannot retroactively recover the missing electrical or
reset evidence.

## December 5 overnight recurrence

After the owner's power cycle, normal hourly reports continued through
12:27 UTC. Battery voltage declined through 3.396 V (05:33), 3.368 (06:32),
3.340 (07:31), 3.296 (08:31), 3.244 (09:30), 3.176 (10:29), 3.088 (11:28)
and **2.898 V (12:27)**. The 05:33 wake was also observed through native API:
fresh distance 35.9448814 in, 2.5 in depth, timer cause 4, clean disconnect
after 6.64 seconds connected.

The last recorded wakeup cause at 12:27:38 remained 4; reset reason remained
`exiting deep sleep mode`. No observed report identifies a watchdog or
brownout reset. That does not exclude a later reset which never connected.
Raw distance at the final report was 36.4566917 in with 2.0 in derived snow.
The next interval remained 60 minutes. UniFi independently last saw the
device at 12:28:27 UTC. At 17:24–17:25 UTC the native API was unreachable and
no newer HA reports existed; the wrappers correctly expired at 13:43 UTC.

This recurrence strongly supports a power limitation near the board guide's
documented 2.9 V cutoff, rather than a timer that simply stops after a fixed
number of cycles. **It does not establish actual cutoff operation, the reason
for discharge, sleep current, ADC accuracy, or recovery hysteresis.**
The historical board guide is not an independent measurement of this unit.
James cannot measure voltage. Output-indicator status and the exact earlier
power-cycle method have not yet been supplied. Do not claim a software or
hardware root cause is proven; physical recovery remains necessary while the
node cannot be reached.

At approximately 18:00 UTC James tried another power cycle and confirmed he
used the **solar-board power switch**, not the ESP32 reset button. A subsequent
three-minute native-API observer never connected, and HA still had no reports
newer than 12:27 UTC at 18:03. Unlike the prior power cycle, this attempt did
not produce verified recovery. The next owner-only check is the power board's
OUTPUT ON indicator before any further switch/button/wiring changes.

## USB charging recovery and confirmed pack

James moved the assembly indoors and connected the **solar board's USB-C
charging input**, not the ATOM USB port. He confirmed the batteries were already
warm and the solar panel was disconnected. At 18:34:09 UTC HA received a fresh
3.332 V report, with `power-on event` / wakeup cause 0. Charging became `on`;
the last-reported percentage helper updated to **2%**, and its timestamp moved
to **2026-12-05T18:34:09+00:00**. This verifies a new live update through both
helpers, not just their static configuration.

The node acquired no valid distance indoors and selected **180 minutes /
`missing distance`**, with maintenance off. Its calibration record and
38.5866165 in baseline remained intact. No indoor recalibration was performed.
Do not interpret missing indoor range as a new confirmed sensor fault, or
indoor range as outdoor snow depth. The three-hour interval means charging
telemetry is intermittent, not a continuous battery monitor.

A privately inspected purchase invoice identifies **EEMB LP505597LC
(3100 mAh)**. James confirmed these are the two installed cells and that their
positive leads are joined together and negative leads joined together
(parallel). [EEMB's product page](https://eemb.com/product-160) identifies this
as a **3.7 V, 3100 mAh low-temperature lithium-polymer pouch cell**, not an
18650. Combined nominal rating is 3.7 V / 6200 mAh; usable capacity, protection,
cell balance and model-specific charging-temperature limits remain unverified;
the actual wiring has not been inspected.
The invoice and private contact/payment details are not committed.

A history query with an explicit end time found no confirmed full-charge
starting point in the retained data. After the December 3 wiring repair,
recorded daily maxima were 3.430 V (Dec 3), 3.372 V (Dec 4) and 3.664 V
(Dec 5 through approximately 18:48 UTC, including charging startup).
No charge-complete `on` report appeared in the captured history. Sparse/deep-sleep telemetry can
miss full-charge intervals, and the ADC is not independently calibrated:
this is **absence of confirmed full charge**, not proof charging never
completed. Earlier pre-repair low readings are not used as a trustworthy
capacity/discharge baseline.

USB charging restored power/reporting where the switch cycle alone had not.
That strongly supports a supply/charge limitation, but does not measure the
quiescent load or establish why solar failed to replenish it. At this checkpoint,
charger-DONE observation and return to the original outdoor mounting were still
pending; the later checkpoint below records DONE and maintenance release.
No new firmware policy or battery-life claim is justified by the current data.

## Maintenance voltage reporting defect — December 5

Maintenance was enabled around 19:00 UTC with the last voltage at 3.84 V.
At 19:05 UTC an HA replay repeated the exact old measurement. Source inspection
identified a separate telemetry defect: the ADC filter discarded every sample
after the first valid filtered batch of the boot, even while the persistent
maintenance switch held the controller awake.

The fix gates reports after the five-sample median instead. Normal
wakes retain one battery report; maintenance permits another fresh filtered
report every 30 seconds (plus up to one 1.25-second batch). Exit retains normal
readiness/deadline behavior. The maintenance switch remains explicit and
persistent; no USB detection or charge-triggered awake policy is added.
Adaptive sleep and persistent calibration are unchanged. Deployment and live
verification are recorded below; this is not a fix for the recurring power/wake
outage.

The battery timestamp helper uses HA `last_reported`, which is **receipt time,
not an acquisition timestamp**. Reconnection/replay can move it forward without
new ADC acquisition; the 19:05 replay is not fresh voltage evidence. Earlier
descriptions of helper timestamp updates establish receipt only unless tied
to an independently observed new boot or acquisition. CHRG indicates the
charger's status output, not measured net current into the battery; neither
CHRG nor these voltage samples prove net charging or full capacity.

### Production deployment and live checkpoint — 19:18:50 UTC

[PR #61](https://github.com/jameskorzekwa/maker-projects/pull/61) merged reviewed
head `69d4049988da0e4fcab4ffbba3aa6c267edabb2f` as
`8155714815bbd2256f5d76264dc953143c9dd692`. Production ESPHome **2026.11.2**
compiled successfully, then OTA succeeded. The running build reported
**2026-12-05 12:14:50 -0700**, config hash **`0x66957354`**. Production YAML
matched the reviewed source exactly except for unchanged credentials;
sleep/calibration headers were unchanged. The implementation passed three
sanitizer suites, 51 HA tests, the YAML ordering guard, full compilation and
both CI checks; review had no blockers. The PR #61 worktree was removed.

The direct native API remained connected continuously from **19:15:50 to
19:18:50 UTC on December 5**. Maintenance was true, charging true, charge
complete false, and the retained baseline was **38.586616516 inches**. The
reported reboot reason was **`Reboot request from esphome.ota`**.

Six new periodic voltage reports were observed at 30-second spacing:

| Time (UTC, December 5) | Voltage |
| --- | --- |
| 19:16:10 | 3.908 V |
| 19:16:40 | 3.910 V |
| 19:17:10 | 3.916 V |
| 19:17:40 | 3.922 V |
| 19:18:10 | 3.914 V |
| 19:18:40 | 3.922 V |

HA's last-reported battery helper was verified at **73%**, with reading time
**2026-12-05T19:18:40+00:00**. Unlike the 19:05 replay, these were new periodic
reports observed on the continuously connected native API. This verifies
maintenance telemetry, not full charge, measured net battery current, capacity,
or a repair of the outdoor wake outage.

The earlier approximately **19:00 UTC boot**, after an owner power cycle,
reported **`other watchdogs`**; it does not establish the exact reset cause.
The existing preferences `0s` warning (coerced to `1ms`) predates this change
and has no demonstrated link to that watchdog reset.

At 19:18:50, maintenance remained ON for owner-approved indoor USB charging.
The later checkpoint below supersedes that status. This documentation follow-up
makes no additional firmware deployment or HA changes.

### Charger DONE and maintenance release — 23:35 UTC

All times below are UTC on **December 5, 2026**. Longer awake observation
showed **3.922 → 3.938 V during 19:19–19:39**, then **4.034–4.058 V during
21:52–22:17**. The `charge_complete` latch first turned ON at
**22:40:48.494767**. This verifies that the charger DONE signal was observed;
it is **not calibrated true SOC, measured usable capacity, or an independent
full-charge measurement**. At the 23:32 query maintenance and CHRG were still
ON, voltage was **4.050 V**, and the helper estimated **90%**. Charging can
top up after DONE has latched; DONE remaining ON does not mean charging stopped.

Under the owner's selected autonomy, maintenance was turned OFF before outdoor
use. HA briefly restarted around 23:32 (not initiated by the observing session);
the initial release command was refused. Release was subsequently verified:
maintenance **OFF at 23:35:28.685635**, **180-minute / `missing distance`**
sleep selection at **23:35:28.686081**, and a clean native-API disconnect at
**23:35:29.682043**. These establish release and disconnect, not a subsequent
natural wake. The production build remained **12:14:50 -0700**, and the
calibration remained **38.586616516 inches**.

CHRG turned OFF at **23:34:45.957573**; DONE remained latched ON. The final
voltage report was **3.998 V at 23:35:13**, with helper **83%** and reading
timestamp **2026-12-05T23:35:13+00:00**. The decline after charging ended
supports treating voltage-derived percentage as an uncalibrated estimate,
not measured remaining capacity or proof of rapid capacity loss.

HA snow/distance remained unavailable indoors. At **23:35:33**, the Weather
endpoint returned **HTTP 200**, **`Cache-Control: no-store`**, and
`{"depth":null,"unit":"in"}`. There is **no valid outdoor recovery claim**.
Pending owner action is physical charger disconnection and remounting at the
original position, guided one step at a time, followed by an actual fresh
outdoor snow reading and natural wakes. Do not recalibrate for this return.
The underlying supply/charging cause of the outage remains unproven.

## Outdoor return and three timer wakes (December 5–6 UTC)

This supersedes the pending-placement status above. James confirmed USB-C
disconnected, original outdoor height/alignment restored, and solar reconnected.
He then reported a power cycle. No recalibration or automatic USB-detection
policy was introduced; maintenance remained OFF.

- **Dec 5 23:39:44:** power-on report, **3.990 V / 82% estimated**,
  **2.5 in** snow, unchanged **38.586616516 in** baseline. The device selected
  **30 minutes / `local accumulation hold`**. Weather returned HTTP 200,
  `no-store`, and `{"depth":2.5,"unit":"in"}` at 23:40:25.
- **Dec 6 00:08:48–55:** first timer wake, cause **4**, reset reason
  **`exiting deep sleep mode`**, with fresh sleep diagnostics. Raw battery
  value and helper timestamp did not advance. A watcher incorrectly requiring
  a changed battery timestamp ended without declaring success; this was a
  verification-condition limitation, not evidence that the timer wake failed.
  No fresh battery sample is claimed for this wake.
- **00:38:18–22:** second timer wake observed through the native API. The
  current boot reported **3.966 V**, **5.0 in** snow, unchanged baseline,
  cause **4**, deep-sleep reset reason, maintenance OFF, and another
  **30-minute accumulation hold**. Clean disconnect observed at 00:38:22.
  The observer subscribed to states, so it could satisfy the firmware's
  subscription gate; its timing is not an unassisted HA-only timing test.
  HA independently showed **79%**, battery reading time **00:38:15**, and
  Weather returned `{"depth":5,"unit":"in"}`. Snow depth is a sensor report,
  not an independently remeasured depth.
- **01:07:50–56:** third timer wake. A non-subscribing native observer connected
  but reached its bounded deadline before capturing disconnect; do not claim
  a clean disconnect from that run. HA confirmed cause **4**, **3.942 V / 76%**,
  reading time **01:07:50**, **5.0 in** snow, maintenance OFF, unchanged
  calibration, and a new **30-minute accumulation hold** selection.

From outdoor return to the third wake, reported voltage fell **48 mV**.
This does not measure six percentage points of consumed capacity. Forecast
entities read at approximately 01:08 UTC reported **27–28°F**, but there is no
battery-temperature measurement. Cooling, post-charge voltage settling,
ADC/divider error and actual consumption remain unresolved contributors.
Three timer wakes do not establish overnight reliability or resolve the
previous supply cutoff.

### Correction: charger DONE is not verified full battery capacity

The agent's conversational claim that the pack was "full" was too strong.
The evidence establishes that the charger's DONE signal was observed, not
independently verified full charge, accurate ADC voltage, usable capacity,
or correct charge termination. The generic helper maps about **4.05 V to 90%**
and **4.20 V to 100%**. The difference between DONE and the reported voltage
is still unexplained; do not redefine 4.05 V as 100% merely to hide it.

Remote readings alone cannot calibrate the voltage divider or establish
battery current. Independent pack-terminal voltage compared with simultaneous
telemetry, and sleep/awake current measurements, would distinguish sensing
error from charging or parasitic-load problems. James has said he cannot
measure voltage himself; arrange an appropriate physical measurement route
with him rather than repeating unsupported firmware changes or claiming that
cold is the proven cause. Sustained outdoor validation remains open.

## December 6 failed acquisition during snowfall

At **02:07:05 UTC** the node woke by timer and published **3.944 V** but no
valid distance. HA snow became unavailable at that time, not because the
device had stopped waking. The node selected **180 minutes / `missing distance`**
at **02:07:33**, while HA's forecast helper requested **30 minutes**.
The source selected the missing-distance fallback before considering even a
valid shorter forecast.

The focused policy correction preserves the forecast freshness checks and
normal successful-acquisition policy: missing distance now uses **30 or 60
minutes** when that interval comes from a valid forecast; otherwise it uses
**180 minutes**. Failed acquisition never permits six-hour sleep and never
consumes accumulation-hold memory. Sampling, calibration, maintenance battery
telemetry and unavailable-on-invalid-distance behavior are unchanged.
This fixes excessive retry delay, not the underlying invalid or inaccurate
ultrasonic measurement. Source/test success does not establish live deployment.

James confirmed his **at-most-3.5-inch** snow observation was directly below
the sensor, while the node had reported 5.0 inches. He also measured roughly
**30.25 inches from the cone's outer rim to "ground"**. Whether that endpoint
was the snow surface or underlying ground remains unconfirmed; the internal
measurement datum was not established. Do not use this ambiguous measurement
to overwrite the retained calibration.

Manufacturer follow-up: [datasheet 11500ai](https://cdn.shopify.com/s/files/1/0550/8091/0899/files/11500.pdf?v=1776367207),
pages 5 and 9, places full-horn range zero at the housing/thread junction,
nominally **2.00 inches behind the front rim**. For the documented MB7389-100
housing, James's rim measurement therefore corresponds to roughly **32.25
inches** to the same target surface. The earlier conversational request for
the sensor's "front face" was imprecise. A fixed housing offset cancels in a
baseline established from electronic range plus known snow depth; it is not
an automatic explanation for the changed snow reading. The tape endpoint
and the measurement discrepancy remain unresolved.

## Range-stream instrumentation after the retry correction

The retry correction was deployed by OTA (811248-byte production binary).
At **02:36:41 UTC** the node emitted the new reason **`missing distance;
forecast retry`** with **30 minutes**, maintenance OFF, and a clean native API
disconnect at **02:36:42**. This proves the new failure-retry branch ran.
The header-only incremental build retained the old compilation timestamp;
that timestamp alone is not evidence of which header was running.
Calibration remained unchanged, and the distance remained invalid.

James subsequently confirmed nothing was covering the sensor opening.
There is still no proven cause for invalid ranging. To distinguish silence
from invalid returns, the diagnostic addition counts UART debug packets and
bytes, parsed `Rdddd` frames, in-range values, values at/below 300 mm, values
at/above 5000 mm, frames accepted by the existing wake gate, and the last
parsed millimeter value.

Counters reset each boot and saturate at 999999. They do not change the parser,
acceptance decision, five-frame median, calibration, battery sampling or sleep
policy. The summary publishes during the existing pre-sleep grace and every
five seconds only while maintenance is ON. `bytes > 0` with `frames = 0`
indicates traffic the existing parser did not recognize; `no_target > 0`
records out-of-range returns, not a physical explanation for them. No packets
cannot by itself distinguish lack of sensor power, wiring or UART trouble.
These are diagnostic capabilities, not a claim that ranging is repaired.
