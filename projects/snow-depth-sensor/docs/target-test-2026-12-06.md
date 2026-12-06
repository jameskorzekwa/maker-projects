# Snow versus rigid-target test — December 6, 2026

## Verified observations (UTC)

Diagnostics firmware from PR #66 was uploaded successfully (811904 bytes).
The running device reports compilation `2026-12-05 19:42:53 -0700`.
Four native sanitizer suites, 51 HA tests, the battery pipeline guard,
production compilation and final-head CI passed. This instrumentation changes
neither range acceptance nor calibration.

- **03:06:49, snow:** 170 parsed frames, all 5000 mm, zero accepted.
  Maintenance OFF at 03:06:29; clean native disconnect at 03:06:50.
  Selected 30 minutes, `missing distance; forecast retry`.
- **03:36:11, rigid target:** James placed a flat target directly on the snow
  under the cone. 23 parsed frames, all in range; five accepted. Median range
  27.007873535 inches; last frame 687 mm. Natural timer wake, maintenance OFF.
  Reported battery 3.956 V. The displayed **11.5 inches was a test artifact,
  not a snow-depth observation**.
- **04:06:12, snow again:** James confirmed target removal. 169 parsed
  frames, all 5000 mm, zero accepted. Natural timer wake, maintenance OFF,
  30-minute forecast retry. Battery 3.966 V; estimated 79%, source receipt
  04:05:44. HA snow became unavailable, replacing the test artifact.
- Subsequent direct Weather API check returned `{"depth":null,"unit":"in"}`.

The target test triggered the existing accumulation hold. No hold-memory
override or calibration was performed. Saved baseline remains
**38.586616516 inches**.

## What this establishes

Snow failure → rigid-target success → snow failure supports target/echo
dependence under these conditions. The UART path was not silent: recognizable
maximum-range frames reached the parser. Inspection of the parser confirms
decimal `Rdddd` millimeter decoding and rejection at 5000 mm.

This does **not** prove that increasing snow depth caused the failure, that
the sensor is undamaged, or that its supply is adequate. A strong target can
be detected by a marginal system. Battery ADC readings are not measurements
of the separately switched nominal 5 V sensor rail. Current, transient rail
voltage and battery temperature remain unmeasured.

James reports the opening clear. His photograph shows the down-facing cone
near a fence and horizontal wires; their actual relationship to the acoustic
beam is not established from that view.

## Accuracy is also unresolved

James clarified that his earlier **30.25-inch rim measurement ended at the
top of the snow**, and that the rigid target rested directly on the snow.
For the documented MB7389-100 full-horn housing, datasheet 11500ai pages 5/9
place range zero nominally two inches behind the rim. Thus that earlier
measurement corresponds to about 32.25 inches from range zero, not 27 inches.
These were not simultaneous measurements. Target position, changing snow,
mounting geometry, unwanted echoes and measurement error remain possible.
A fresh physical reference was requested but has not been supplied.
Do not change baseline to conceal this discrepancy.

## Manufacturer context and limits

- [MB7389 product](https://maxbotix.com/products/mb7389): installed model.
- [Series datasheet](https://cdn.shopify.com/s/files/1/0550/8091/0899/files/11500.pdf?v=1776367207):
  MB7389 selects the largest ultrasonic reflection; nominal housing dimensions
  and reference location are on pages 5 and 9.
- [Manufacturer snow measurement guidance](https://maxbotix.com/pages/ultrasonic-rangefinder-for-snow-level-measurement):
  discusses sensitivity for fresh snow and recommends its snow-specific
  MB7354. Those performance claims do not certify the installed MB7389.

These distinctions justify further physical validation, not an untested
replacement purchase or a software claim of repair.

## Open acceptance requirements

Maintenance telemetry and failed-range retry corrections are deployed and
verified; their PRs and completed worktrees are cleaned up. Natural outdoor
wakes have occurred, but reliable and accurate snow acquisition has not.
Charger DONE was observed during indoor charging; independently verified full
charge/capacity, sensor-rail integrity and sustained outdoor battery reliability
are still outstanding.

The next useful physical evidence is a fresh rim-to-target distance with a
rigid target at a known position, followed by comparison to the native range.
Electrical diagnosis requires someone equipped to measure the sensor supply;
James has said he cannot measure battery voltage himself. Remote telemetry
cannot substitute for either reference. No further reboot, firmware change,
or recalibration is justified merely to obtain a plausible display value.
