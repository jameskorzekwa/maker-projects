# Solar Snow Depth Sensor

**Current investigation (December 6):** maintenance is OFF. Periodic maintenance
voltage telemetry and snowfall-aware failed-range retries are deployed.
Snow-only ranging is still failing despite successful rigid-target acquisition;
accuracy and battery/power reliability remain unverified. See the
[controlled target test](docs/target-test-2026-12-06.md) for current evidence;
older commissioning/status entries below are historical, not proof of repair.

This project measures the distance from a fixed outdoor mount to the snow surface and reports the calculated snow depth to Home Assistant through ESPHome. The build uses an M5Stack ATOM Echo, a MaxBotix MB7389 ultrasonic sensor behind a GPIO-switched load switch, a CN3791/CN5305 MPPT solar manager, two EEMB LP505597LC lithium-polymer cells in parallel, and battery/charge telemetry read from the board's VBAT/CHRG/DONE monitoring header via reclaimed ATOM audio pins.

The July build was bench-verified; final mounting/calibration status has not
been reverified. On 2026-11-19 James reported that solar charging cannot keep
up with consumption, and confirmed replacing the original cell with **two
3,100 mAh cold-tolerant batteries**. On December 5 he confirmed the model as
**EEMB LP505597LC** and the wiring as **parallel**: 3.7 V nominal and
6,200 mAh nominal total. Charge-temperature limits, wiring protection and
actual usable capacity remain unverified; actual wiring has not been inspected.
These are pouch cells, not 18650s.

**Recovery, 2026-12-03:** James repaired a disconnected main-board power wire.
After outdoor placement/power-cycling, HA received a fresh **32.2047-inch
distance**, calculated **4.0 inches of snow** using the existing 36-inch
baseline, **3.412 V**, and charging on. This is measurement recovery, not a
new baseline calibration. The stale-value helper bug was also corrected:
missing or expired input now shows unavailable rather than indefinitely
holding zero snow or 99% battery. See the
[December recovery record](docs/recovery-2026-12.md).
The December 5 owner correction now makes the explicitly labeled
[last-reported battery estimate](docs/battery-estimate-2026-12.md) an exception:
its retained value and report time remain visible during an outage while HA
retains the numeric source. Snow, distance and voltage still expire.

**Deployed with owner approval, 2026-11-19 21:48 UTC:** measurement-driven
sleep retaining the 15-minute sleep interval. OTA and the running build identity
were verified; the original live configuration used 60-second wakes. Fresh
battery voltage reached HA, but the real distance entity was unknown at that
time (also observed before deployment; recovered December 3). Do not interpret a held template distance
as a fresh measurement. See
[low-power investigation and validation](docs/low-power-2026-11.md).

**Adaptive sleep deployed, 2026-12-03 20:28 UTC:** owner-approved intervals are six
hours only with both forecasts clear and no measured snow, three hours for
fallback/stable snow, one hour for forecast risk, and 30 minutes for local
accumulation or fresh current snow. The HA forecast package is installed and
verified; the HA Builder build and OTA completed, and the new running build
reported fresh distance/voltage and **30 minutes**, reason
**`local accumulation hold`**. Existing ground snow triggers this initial
cautious hold; it does not prove active accumulation. All four adaptive
helpers are now live with selected-sleep-plus-15-minute freshness. The automatic
wake at **20:58:04.102 UTC** verified the same build, fresh **32.0866127 in**
distance and **3.424 V**, retained 30-minute local hold, and maintenance off.
That wake's **4.0-in** display used the **uncalibrated default 36-inch baseline**:
James measured **6.5 in directly under the sensor**. Adaptive PR #55 is merged
(head `88d2afa`, merge `7388387`). Calibration firmware was uploaded at
**21:27–21:28 UTC**; fresh capture applied the measured **6.5-inch** reference
at **21:28:19.212 UTC**, with baseline **38.5866165 inches**. The main HA Snow
Depth helper confirmed **6.5 inches** at **21:28:45.254 UTC**. Identical-image
reupload/reboot retained the calibration with a fresh measurement; maintenance
is off and the sensor returned to sleep for **180 minutes**, reason
**`stable existing snow`**. This is reboot evidence, not a power-cut test or
an observed three-hour automatic wake. See the [calibration checkpoint](docs/calibration-2026-12.md) and the
[adaptive sleep record](docs/adaptive-sleep-2026-12.md) for persistence,
freshness, the six-hour blind window, and outstanding live verification.

**Maintenance telemetry deployed, 2026-12-05:** PR #61 merged as `8155714`;
production ESPHome 2026.11.2 build **12:14:50 -0700**, config hash
`0x66957354`, compiled and OTA succeeded. A continuous native-API connection
from **19:15:50–19:18:50 UTC** verified six fresh 30-second voltage reports
(3.908–3.922 V), charging on, charge complete off, unchanged
**38.586616516-inch** baseline, and HA battery helper **73%** with reading
time **19:18:40 UTC**. This verifies telemetry, not full charge, net current
or an outdoor wake fix. See the
[deployment and observation checkpoint](docs/wake-outage-2026-12-04.md#production-deployment-and-live-checkpoint--191850-utc).

**Final indoor checkpoint, 23:35 UTC December 5:** charger DONE first latched
at **22:40:48 UTC**; this is not calibrated SOC or an independent capacity/full-charge
measurement. Maintenance was verified **OFF at 23:35:28 UTC**, with
**180-minute / `missing distance`** sleep selected and clean API disconnect.
Build and calibration were unchanged. Final voltage was **3.998 V / 83% estimate**
at **23:35:13 UTC**, after CHRG went off; DONE stayed latched ON.
Charger unplug/remount and fresh outdoor snow/natural wakes remain pending;
the Weather endpoint still returned null depth indoors. See the
[final evidence and limits](docs/wake-outage-2026-12-04.md#charger-done-and-maintenance-release--2335-utc).

## Documentation

- **[Solar Power Board Guide](docs/solar-power-board-guide.md)** — CN3791/CN5305 MPPT board setup, complete power wiring, rewire procedure, and burn-in acceptance test
- **[MB7389 Sensor Guide](docs/mb7389-sensor-guide.md)** — sensor wiring, serial divider, capacitors, ESPHome configuration, mounting constraints, and calibration
- **[Adaptive Sleep Record](docs/adaptive-sleep-2026-12.md)** — forecast/local-snow policy, validation, and deployment status
- **[Calibration Record](docs/calibration-2026-12.md)** — applied fresh calibration, reboot evidence, installed Weather controls, and verification limits

## Current Status

| Area | Status |
| --- | --- |
| Controller | M5Stack ATOM Echo (ESP32-PICO-D4); internal speaker removed to reduce deep-sleep current |
| Distance sensor | MaxBotix MB7389-100 installed and verified 2026-07-22 (true-TTL serial confirmed; 10k + 2×10k-series divider to GPIO32) |
| Sensor power | Pololu #2810 load switch on GPIO26; sensor fully off during deep sleep |
| Power manager | CN3791/CN5305 MPPT solar manager board: always-on 3.3 V to the ATOM, 5 V rail for the sensor (rewire documented 2026-07-23) |
| Battery | Two EEMB LP505597LC 3.7 V/3,100 mAh low-temperature lithium-polymer pouch cells in parallel, model and topology owner-confirmed 2026-12-05. 6,200 mAh nominal, not measured usable capacity. Original UltraFire cell retired. |
| Battery telemetry | Board VBAT header → 100k/100k divider → GPIO33 ADC. HA shows a [last-reported percentage estimate](docs/battery-estimate-2026-12.md) with a companion reading timestamp; it is not calibrated or live SOC and remains visible during outages. The unused firmware percentage output remains unknown and is hidden from auto-populated dashboards. Indoor USB charging through the solar board restored reporting at **18:34 UTC December 5**, with **3.332 V / 2%** and reading time **18:34:09 UTC**. Full charge and normal outdoor wakes remain unverified; see the [outage and recovery record](docs/wake-outage-2026-12-04.md). |
| Charge telemetry | CHRG → GPIO19 (charging binary sensor); DONE → GPIO22 feeding a per-wake **latch** ("Charge Complete" = DONE asserted at any point in the wake window — defeats the load-sag sampling problem) |
| Solar panel | NEWCONNY YXC-001, two 5 V/8 W panels; wired directly to the solar terminals (MPPT DIP at the 5 V setting) |
| Firmware | Maintenance telemetry PR #61 merged (`8155714`) and deployed December 5: ESPHome 2026.11.2, build 12:14:50 -0700, hash `0x66957354`. Six fresh periodic reports verified while held awake. Sleep/calibration headers unchanged. No measured battery-life gain or outdoor wake fix established. |
| Calibration | Calibrated from fresh five-frame capture December 3 at 21:28:19.212 UTC: baseline 38.5866165 in, derived/main snow 6.5 in, replacing the historical uncalibrated 4.0-in display. December 5 OTA retained baseline 38.586616516 in. Maintenance currently ON for indoor USB charging; must be OFF before outdoor use. Weather → Snow Sensor controls installed with confirmations. Matching the supplied reference is not independent accuracy validation. |

## System Overview

```mermaid
flowchart LR
    PANEL[5 V solar panel assembly] -->|solar terminals, MPPT DIP 5 V| PM[WatangTech MPPT solar manager]
    BATT[Two LP505597LC cells in parallel] --- PM
    PM -->|always-on 3.3 V header| ATOM[M5Stack ATOM Echo 3.3 V pin]
    PM -->|5 V header| SW[Pololu 2810 load switch]
    PM -->|VBAT via 100k/100k divider| ATOM
    PM -->|CHRG via 10k to G19, DONE via 10k to G22| ATOM
    ATOM -->|GPIO26 enable| SW
    SW -->|switched 5 V| MB[MaxBotix MB7389]
    MB -->|TTL serial via 10k/20k divider to GPIO32| ATOM
    ATOM -->|Wi-Fi / ESPHome API| HA[Home Assistant]
```

## Parts

| Component | Quantity | Role | Source |
| --- | ---: | --- | --- |
| M5Stack ATOM Echo | 1 | ESP32-PICO-D4 controller (speaker removed) | [M5Stack](https://docs.m5stack.com/en/atom/atomecho), [Amazon](https://www.amazon.com/dp/B0C7QSVPB2) |
| MaxBotix MB7389-100 (HRXL-MaxSonar-WRMT) | 1 | Distance sensor: 300–5000 mm, 1 mm resolution, temperature-compensated, 3/4-in NPS housing | [MaxBotix](https://maxbotix.com/products/mb7389) |
| Pololu Mini MOSFET Slide Switch LV (#2810) | 1 | GPIO26-controlled sensor power switch (slide switch stays OFF) | [Pololu](https://www.pololu.com/product/2810) |
| WatangTech MPPT solar manager board (CN3791/CN5305) | 1 | Solar/USB-C charging plus always-on 5 V/2A and 3.3 V/1A outputs | [Amazon](https://a.co/d/08eKKVoD) |
| EEMB LP505597LC, 3.7 V/3,100 mAh low-temperature Li-polymer pouch cells | 2 | Existing parallel pair, owner-confirmed 2026-12-05 and matched to purchase invoice. Charge-temperature specification and protection remain to be verified. | [Manufacturer](https://eemb.com/product-160) |
| NEWCONNY YXC-001 panel assembly | 1 set | Two 5 V/8 W panels | [Amazon](https://www.amazon.com/dp/B0DZC69ZHL) |
| 10 kΩ resistors ×3 (one series + two in series as the 20 kΩ shunt) | 3 | 5 V→3.3 V serial divider | |
| 100 µF electrolytic + 0.1 µF ceramic | 1 each | Sensor supply decoupling at the sensor pins | |
| 100 kΩ resistors | 2 | VBAT voltage divider into GPIO33 | |
| 10 kΩ resistors | 2 | Series protection on the CHRG/DONE monitoring lines | |

## Wiring Summary

Full step-by-step wiring lives in the two guides above. The short version:

| From | To | Notes |
| --- | --- | --- |
| MPPT board 3.3 V header | ATOM Echo `3.3V` pin | Always-on ESP32 supply; the ATOM `5V` pin is unused |
| MPPT board 5 V header | Pololu #2810 `VIN` | Switched sensor supply |
| ATOM GPIO26 | Pololu #2810 `ON` pin | 100 kΩ pulldown to GND; sensor off during sleep |
| Pololu `VOUT` | MB7389 pin 6 (V+) | 100 µF + 0.1 µF across pins 6/7 at the sensor |
| MB7389 pin 5 | 10 kΩ → GPIO32, 20 kΩ → GND | TTL serial, idle high, 9600 8-N-1 |
| Parallel LP505597LC pair | MPPT battery input | Owner confirms parallel; exact connector/termination and protection were not inspected. The old onboard-18650-holder description is historical, not current wiring guidance. |
| Panel + / − | MPPT board solar terminals | Direct connection; MPPT DIP at the 5 V setting |
| MPPT `VBAT` | 100k → junction → GPIO33; junction → 100k → GND | Battery voltage ADC (×2 in firmware) |
| MPPT `CHRG` | 10 kΩ → GPIO19 | Charging status, active low, internal pull-up |
| MPPT `DONE` | 10 kΩ → GPIO22 | Charge complete, active low, internal pull-up |

GPIO19/22/33 are reclaimed ATOM Echo audio pins — safe in this build because the speaker was removed and the microphone is unused (they attach only to unused audio-chip inputs). GPIO23 stays unused (entangled with the mic); GPIO21/25 are free since the I2C monitors were retired. Disconnect the 3.3 V feed before flashing the ATOM over USB.

## ESPHome Configuration

The source configuration is
[`esphome/snow-depth-sensor-mb7389-production.yaml`](esphome/snow-depth-sensor-mb7389-production.yaml).
It now requires `wake_policy.h`, `sleep_policy.h`, and `calibration_policy.h`.
The calibration update was uploaded December 3 at 21:27–21:28 UTC. The adaptive
build was uploaded December 3, with its running identity and initial sleep
decision verified. See the
[November deployment record](docs/low-power-2026-11.md) and
[December deployment record](docs/adaptive-sleep-2026-12.md).
`secrets.example.yaml` contains
placeholders for isolated builds, not credentials or a deployable artifact.
OTA requires the "Snow Sensor OTA Mode" switch during a wake window; preserve
a recovery route before attempting shorter-window firmware.

## Snow Depth Calculation

```text
snow_depth_inches = max(0, (bare_ground_mm - current_distance_mm) / 25.4)
```

Use the stable sensor reading over bare ground as the baseline, not a tape measurement. Reject 5000 mm ("no target") and values at or below 300 mm (min-range clamp); the firmware already does both. Home Assistant template sensors use retained numeric readings only within their freshness window; missing or expired inputs become unavailable. The deployed adaptive policy uses unrounded filtered distance for its cumulative 0.5-inch accumulation threshold, not the rounded HA snow-depth helper.

Missing-distance retry policy: a valid current snowfall forecast requests
30 minutes, and a valid snow-risk forecast requests 60 minutes even when
acquisition failed. Without either fresh forecast, missing distance still
uses 180 minutes, never six hours. No invalid range is published as snow and
failed acquisition does not consume persistent accumulation-hold cycles.
This corrects the previous unconditional three-hour failure fallback.

With snow present, calibration instead uses a freshly measured
depth directly beneath the sensor: `baseline = fresh distance + known depth`.
The 6.5-inch commissioning used a new five-frame capture after request
acceptance, producing 38.5866165 inches rather than a static 38.5-inch offset
inferred from an old 32-inch reading. Its baseline also feeds local sleep decisions;
successful calibration explicitly rebases the accumulation reference without
creating a false accumulation hold. See [CALIBRATION.md](home-assistant/CALIBRATION.md).

Mounting math: maximum measurable snow ≈ mounting height − 11.8 in (the sensor's 300 mm minimum range). 40–48 in above bare ground is the sweet spot; keep walls, posts, and 90° corners out of the ~11° beam. Full constraints in the [sensor guide](docs/mb7389-sensor-guide.md).

## Photos

| | |
| --- | --- |
| <img src="photos/current-a02-assembly.jpg" alt="Bench assembly with the ATOM Echo and ultrasonic sensor" width="420"><br>Bench assembly (pre-MB7389) | <img src="photos/atom-echo-speaker-removed.jpg" alt="ATOM Echo with the internal speaker removed" width="420"><br>ATOM Echo, speaker removed |
| <img src="photos/mounting-test-false-echo.jpg" alt="Mounting test showing a false echo from a nearby surface" width="420"><br>Mounting test (false-echo lesson: keep surfaces out of the beam) | |

Photos of the MB7389 build and final outdoor mount still to be added.

## Commissioning Checklist (remaining)

1. Run the MPPT-board burn-in: 24 h of unattended wake/sleep cycles on battery only, plus a charger plug/unplug during a sleep window, with the output surviving both.
2. Add and verify a battery fuse before permanent installation; record the exact cell model and charge-temperature range.
3. Confirm the Charging binary sensor turns on in sunlight and Charge Complete at 4.2 V.
4. Mount outdoors per the beam-clearance rules, record the bare-ground baseline, and update the Home Assistant snow-depth calculation.
5. Add a hardware low-temperature charge cutoff before winter (the cell must not charge below 0 °C).
6. Weatherproof rear electronics, cable entries, and the battery compartment; verify OTA mode still works through a complete update.

## Schematics and References

[`schematics/README.md`](schematics/README.md) catalogs manufacturer documentation for the hardware. Manufacturer documents are linked rather than copied where redistribution rights are unclear.

## Safety Notes

- Disconnect the panel, battery, and charger before changing wiring; verify every polarity with a multimeter — connector housings are not a polarity standard.
- Verify the replacement cells' manufacturer charge-temperature limits.
  "Cold tolerant" discharge does not establish permission to charge below
  freezing. A suitable hardware cold-charge cutoff remains mandatory unless
  the exact cell/charger combination is verified safe for those temperatures.
- When paralleling cells: identical model/capacity/age, voltages matched within a few hundredths, and an individual fuse per positive lead.
- Never feed the MPPT board's solar input and USB-C charge input at the same time.
- Protect the battery from water, crushing, puncture, and direct solar heating; add strain relief before unattended outdoor operation.

## Revisions

| Date | Change |
| --- | --- |
| 2026-07-18 | Initial project documentation from the live configuration, Google Docs, Codex design session, and build photos |
| 2026-07-19 | Overnight deep discharge in diagnostic mode; MAX17043 state-of-charge reset observed, voltage remained trustworthy |
| 2026-07-20 | Production low-power firmware deployed over OTA; wake/sleep cycle verified; weak-light charging hiccup characterized |
| 2026-07-21 | Documentation reconciled and merged to main; printable sensor hood model added |
| 2026-07-22 | MB7389 conversion completed and verified: TTL serial confirmed (no RX inversion), serial divider corrected to series resistors, Pololu #2810 switched power, production deep-sleep firmware deployed |
| 2026-07-23 | Power system rewired: Waveshare (D) retired after light-load auto-off, mode dropout, and charge-event shutdowns; CN3791/CN5305 MPPT board provides always-on 3.3 V ESP32 feed and switched 5 V sensor rail |
| 2026-07-24 | Documentation restructured to current components only; historical guides and retired configs removed (preserved in git history) |
| 2026-07-24 | WatangTech board installed and flashed: battery moved to the onboard 18650 holder; MAX17043 and INA219 retired; VBAT/CHRG/DONE monitoring added on reclaimed audio pins G33/G19/G22; I2C bus removed |
| 2026-07-26 | Drain calibration: 30.0 h full-to-cutoff, ~113 cycles without documented dropouts; voltage curve flashed. The ~400 mAh capacity figure was inferred using assumed average current, not independently capacity-tested. |
| 2026-11-19 | Owner confirmed replacement with two 3,100 mAh cold-tolerant cells. Prepared measurement-driven sleep candidate and regression tests; no deployment or new current measurement. |
