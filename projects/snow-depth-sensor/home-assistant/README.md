# UI template helper options

`helper-options.json` maps existing HA config-entry IDs to desired sensor
options-flow inputs, in order: Snow Depth, Distance, Voltage, Battery. It is
not YAML integration configuration or a `.storage` replacement. Use each
object with the corresponding existing helper's options flow; preserve other
existing entry metadata. Availability belongs under
`additional_options.availability` (HA 2026.12).

The distance source already reports **inches**. Snow depth keeps the existing
36-inch baseline, nearest 0.5-inch rounding (Jinja common/ties-to-even), and
zero floor. Pass-through helpers preserve their source's numeric measurement.
Every helper retains its device association, unit, device class, and
`measurement` state class.

Availability requires a finite numeric source and a valid `last_reported`
between now and 1,500 seconds ago, inclusive. Missing, unknown, unavailable,
NaN, infinity, expired, or future-dated sources fail closed. State templates
return `none` for nonnumeric input and never fall back to `this.state`.
During normal sleep, the source's retained numeric reading remains usable
only within that freshness window; an explicit unavailable/unknown state
becomes unavailable immediately. No last-good-value cache is introduced.

`now()` makes HA reevaluate freshness on its time-template schedule (normally
each minute). The predicate rejects ages over 25 minutes at evaluation time;
the visible transition can lag the cutoff until the next scheduled evaluation.
`last_reported` tracks HA reports, not independently verified physical sampling.

## Local regression checks

Requires Python 3 and Jinja2 (tested with Jinja2 3.1.6):

```sh
python3 -m unittest discover -s projects/snow-depth-sensor/home-assistant -p 'test_*.py' -v
```

Tests load and render the **exact JSON templates** with strict Jinja and HA
global mocks. They cover finite/nonnumeric input, missing entities/timestamps,
freshness boundaries, unchanged sleeping sources, clock-only expiration, and
snow-depth math. These are local regression checks, not HA integration tests.
All eight state/availability templates rendered successfully through the live
HA template API, and all four options flows completed on **2026-12-03
19:59:44 UTC**. Live results were snow **4.0 in**, distance **32.2047 in**,
voltage **3.412 V**, and battery percentage **unavailable** (the correct result
for its unknown source, replacing a stale 99.3%).

Independent review found no blocking defects. Local clock-advancement tests
and live template rendering do **not** independently exercise HA's scheduled
minute-boundary expiration or recovery on an unchanged source report; those
remain integration-test limits. No firmware was changed or flashed as part of
this helper repair.
