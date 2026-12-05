"""Render the shipped JSON templates against small, strict HA-global mocks."""

import json
import math
from datetime import datetime, timedelta, timezone
from pathlib import Path
from types import SimpleNamespace
import unittest

from jinja2 import Environment, StrictUndefined


OPTIONS = json.loads(Path(__file__).with_name("helper-options.json").read_text())
READING_TIME = json.loads(
    Path(__file__).with_name("battery-reading-time.json").read_text()
)
NOW = datetime(2026, 12, 3, 12, tzinfo=timezone.utc)
DISTANCE = "sensor.snow_depth_sensor_a02yyuw_distance"
SNOW_DEPTH = "sensor.front_yard_snow_depth_sensor_snow_sensor_calibrated_snow_depth"
VOLTAGE = "sensor.front_yard_snow_depth_sensor_snow_sensor_battery_voltage"
BATTERY_ID = "01KXEXC2R9D8Q8JBMM3Z7S335S"
SCHEDULE = "sensor.front_yard_snow_depth_sensor_snow_sensor_next_sleep_minutes"
ANCHORS = ((3.3, 0), (3.5, 10), (3.7, 30), (3.8, 50), (3.9, 70), (4.05, 90), (4.2, 100))
CASES = (
    ("01KC06WNTDJPEMJH7KHSZT12RT", SNOW_DEPTH, "in", "distance"),
    ("01KXEXAYHBG7SQYJ99GPGYM1XD", DISTANCE, "in", "distance"),
    ("01KXEXC28KPJQ6J4BV6MAV7190", VOLTAGE, "V", "voltage"),
    # Estimated percentage derived from raw voltage, not the firmware NaN entity.
    (BATTERY_ID, VOLTAGE, "%", "battery"),
)
# Fresh, valid sample per helper; the battery estimate rejects implausible volts.
SAMPLE = {entry_id: "34.6" for entry_id, *_ in CASES}
SAMPLE[BATTERY_ID] = "3.85"
# Snow, distance, and voltage must expire. The battery estimate is the one
# intentional exception (owner correction, 2026-12-05): it keeps showing the
# last reported estimate when stale, labeled with its reading time.
EXPIRING_CASES = CASES[:3]
assert BATTERY_ID not in {case[0] for case in EXPIRING_CASES}
SLEEP_LIMITS = ((None, 1500), (30, 2700), (60, 4500), (180, 11700), (360, 22500))


def is_number(value):
    try:
        return math.isfinite(float(value))
    except (TypeError, ValueError):
        return False


def as_timestamp(value, default=None):
    try:
        return value.timestamp()
    except (AttributeError, TypeError, ValueError):
        return default


class States:
    def __init__(self, entities):
        self.entities = entities

    def __call__(self, entity_id):
        source = self.entities.get(entity_id)
        return source.state if source is not None else "unknown"

    def __getitem__(self, entity_id):
        return self.entities.get(entity_id)


def render(template, entities, now=NOW):
    env = Environment(undefined=StrictUndefined)
    env.globals.update(
        states=States(entities),
        is_number=is_number,
        as_timestamp=as_timestamp,
        now=lambda: now,
    )
    # No `this` mock: any reintroduced stale-state fallback must fail.
    return env.from_string(template).render().strip()


class HelperOptionsTests(unittest.TestCase):
    def test_metadata_and_template_shape(self):
        self.assertEqual(set(OPTIONS), {case[0] for case in CASES})
        for entry_id, source, unit, device_class in CASES:
            with self.subTest(entry_id=entry_id):
                options = OPTIONS[entry_id]
                self.assertEqual(options["unit_of_measurement"], unit)
                self.assertEqual(options["device_class"], device_class)
                self.assertEqual(options["state_class"], "measurement")
                self.assertEqual(
                    options["device_id"], "c0a5346232e98b8a2866e35e4b81602a"
                )
                self.assertNotIn("availability", options)
                availability = options["additional_options"]["availability"]
                self.assertIn(source, availability)
                self.assertIn("last_reported", availability)
                self.assertIn("now()", availability)
                self.assertNotIn("this.state", json.dumps(options))

    def test_invalid_states_fail_closed(self):
        for entry_id, source, *_ in CASES:
            options = OPTIONS[entry_id]
            for value in ("unknown", "unavailable", "NaN", "nan", "inf", "-inf", "", "bad", None):
                with self.subTest(entry_id=entry_id, value=value):
                    entities = {source: SimpleNamespace(state=value, last_reported=NOW)}
                    self.assertEqual(render(options["state"], entities), "None")
                    self.assertEqual(
                        render(options["additional_options"]["availability"], entities),
                        "False",
                    )

    def test_missing_source(self):
        for options in OPTIONS.values():
            self.assertEqual(render(options["state"], {}), "None")
            self.assertEqual(
                render(options["additional_options"]["availability"], {}), "False"
            )

    def test_freshness_boundaries_and_sleep(self):
        for entry_id, source, *_ in EXPIRING_CASES:
            template = OPTIONS[entry_id]["additional_options"]["availability"]
            # last_changed is deliberately ancient; unchanged fresh reports count.
            for age, available in (
                (0, True), (900, True), (1499.999, True), (1500, True),
                (1500.001, False), (3600, False), (-1, False),
            ):
                with self.subTest(entry_id=entry_id, age=age):
                    entities = {
                        source: SimpleNamespace(
                            state=SAMPLE[entry_id],
                            last_reported=NOW - timedelta(seconds=age),
                            last_changed=NOW - timedelta(days=7),
                        )
                    }
                    self.assertEqual(render(template, entities), str(available))

    def test_clock_expiration_without_source_change(self):
        for entry_id, source, *_ in EXPIRING_CASES:
            entities = {source: SimpleNamespace(state=SAMPLE[entry_id], last_reported=NOW)}
            template = OPTIONS[entry_id]["additional_options"]["availability"]
            self.assertEqual(render(template, entities), "True")
            self.assertEqual(
                render(template, entities, NOW + timedelta(seconds=1501)), "False"
            )

    def test_adaptive_sleep_freshness(self):
        schedule_id = "sensor.front_yard_snow_depth_sensor_snow_sensor_next_sleep_minutes"
        for entry_id, source, *_ in EXPIRING_CASES:
            template = OPTIONS[entry_id]["additional_options"]["availability"]
            for minutes in (30, 60, 180, 360):
                entities = {
                    source: SimpleNamespace(state=SAMPLE[entry_id], last_reported=NOW),
                    schedule_id: SimpleNamespace(state=str(minutes)),
                }
                expiry = NOW + timedelta(minutes=minutes + 15)
                with self.subTest(entry_id=entry_id, minutes=minutes):
                    self.assertEqual(render(template, entities, expiry), "True")
                    self.assertEqual(
                        render(template, entities, expiry + timedelta(seconds=1)), "False"
                    )
            for invalid in ("unknown", "unavailable", "nan", "inf", "-1", "0", "720", "45"):
                entities = {
                    source: SimpleNamespace(state=SAMPLE[entry_id], last_reported=NOW),
                    schedule_id: SimpleNamespace(state=invalid),
                }
                self.assertEqual(
                    render(template, entities, NOW + timedelta(seconds=1501)), "False"
                )

    def test_missing_or_invalid_report_timestamp(self):
        for entry_id, source, *_ in CASES:
            template = OPTIONS[entry_id]["additional_options"]["availability"]
            for obj in (
                SimpleNamespace(state=SAMPLE[entry_id]),
                SimpleNamespace(state=SAMPLE[entry_id], last_reported=None),
                SimpleNamespace(state=SAMPLE[entry_id], last_reported="bad"),
            ):
                with self.subTest(entry_id=entry_id, obj=obj):
                    self.assertEqual(render(template, {source: obj}), "False")

    def test_snow_uses_coherent_node_measurement(self):
        template = OPTIONS[CASES[0][0]]["state"]
        for depth in ("0", "0.5", "1", "6.5", "120"):
            with self.subTest(depth=depth):
                entities = {
                    SNOW_DEPTH: SimpleNamespace(state=depth),
                    DISTANCE: SimpleNamespace(state="37"),
                    "sensor.front_yard_snow_depth_sensor_snow_sensor_ground_baseline":
                        SimpleNamespace(state="99"),
                }
                self.assertEqual(float(render(template, entities)), float(depth))
        self.assertEqual(render(template, {DISTANCE: SimpleNamespace(state="30")}), "None")

    def test_pass_through_numeric_measurements(self):
        for entry_id, source, *_ in CASES[1:3]:
            for value in ("0", "37.0079", "4.125", "99.3", "-1", "1e2"):
                with self.subTest(entry_id=entry_id, value=value):
                    entities = {source: SimpleNamespace(state=value, last_reported=NOW)}
                    self.assertEqual(float(render(OPTIONS[entry_id]["state"], entities)), float(value))
                    self.assertEqual(
                        render(OPTIONS[entry_id]["additional_options"]["availability"], entities),
                        "True",
                    )



def expected_percent(volts):
    """Independent reference for the documented piecewise-linear heuristic."""
    if volts <= ANCHORS[0][0]:
        return 0
    if volts >= ANCHORS[-1][0]:
        return 100
    for (v0, p0), (v1, p1) in zip(ANCHORS, ANCHORS[1:]):
        if volts <= v1:
            return round(p0 + (volts - v0) * (p1 - p0) / (v1 - v0))
    raise AssertionError(volts)


class BatteryEstimateTests(unittest.TestCase):
    state = OPTIONS[BATTERY_ID]["state"]
    availability = OPTIONS[BATTERY_ID]["additional_options"]["availability"]

    def estimate(self, volts, extra=None):
        entities = {VOLTAGE: SimpleNamespace(state=str(volts), last_reported=NOW)}
        entities.update(extra or {})
        return render(self.state, entities)

    def test_reads_raw_voltage_not_firmware_percentage(self):
        options = json.dumps(OPTIONS[BATTERY_ID])
        self.assertIn(VOLTAGE, options)
        self.assertNotIn("snow_sensor_battery'", options)
        self.assertNotIn('snow_sensor_battery"', options)
        nan_percent = {
            "sensor.front_yard_snow_depth_sensor_snow_sensor_battery":
                SimpleNamespace(state="nan", last_reported=NOW),
        }
        self.assertEqual(self.estimate("3.8", nan_percent), "50")
        self.assertEqual(render(self.state, nan_percent), "None")
        self.assertEqual(render(self.availability, nan_percent), "False")

    def test_anchors(self):
        for volts, percent in ANCHORS:
            with self.subTest(volts=volts):
                self.assertEqual(self.estimate(volts), str(percent))

    def test_midpoints_and_interpolation(self):
        for (v0, p0), (v1, p1) in zip(ANCHORS, ANCHORS[1:]):
            mid = (v0 + v1) / 2
            with self.subTest(volts=mid):
                self.assertEqual(self.estimate(mid), str(round((p0 + p1) / 2)))
        for volts, percent in (
            ("3.406", 5), ("3.412", 6), ("3.6", 20), ("3.75", 40), ("3.928", 74),
            ("3.4", 5), ("4.1", 93), ("4.125", 95),
        ):
            with self.subTest(volts=volts):
                self.assertEqual(self.estimate(volts), str(percent))
                self.assertEqual(percent, expected_percent(float(volts)))

    def test_whole_percent_output(self):
        for millivolts in range(2000, 4501):
            volts = millivolts / 1000
            result = self.estimate(volts)
            with self.subTest(volts=volts):
                self.assertRegex(result, r"^\d{1,3}$")
                self.assertEqual(int(result), expected_percent(volts))

    def test_clamps_inside_plausible_range(self):
        for volts, percent in (
            ("2.0", 0), ("2.5", 0), ("3.0", 0), ("3.29", 0),
            ("4.21", 100), ("4.3", 100), ("4.5", 100),
        ):
            with self.subTest(volts=volts):
                self.assertEqual(self.estimate(volts), str(percent))
                entities = {VOLTAGE: SimpleNamespace(state=volts, last_reported=NOW)}
                self.assertEqual(render(self.availability, entities), "True")

    def test_monotonic(self):
        previous = -1
        for millivolts in range(2000, 4501):
            value = int(self.estimate(millivolts / 1000))
            self.assertGreaterEqual(value, previous, millivolts)
            self.assertTrue(0 <= value <= 100)
            previous = value

    def test_invalid_or_implausible_voltage_is_unavailable(self):
        for volts in (
            "1.999", "0", "-3.7", "4.501", "5", "37.0079", "nan", "NaN", "inf",
            "-inf", "unknown", "unavailable", "", "bad", None,
        ):
            with self.subTest(volts=volts):
                entities = {VOLTAGE: SimpleNamespace(state=volts, last_reported=NOW)}
                self.assertEqual(render(self.state, entities), "None")
                self.assertEqual(render(self.availability, entities), "False")

    def test_expiring_helpers_keep_sleep_limit(self):
        for entry_id, *_ in EXPIRING_CASES:
            availability = OPTIONS[entry_id]["additional_options"]["availability"]
            with self.subTest(entry_id=entry_id):
                self.assertIn("max_age", availability)
                self.assertIn("sleep * 60 + 900", availability)
                self.assertIn("1500", availability)
        self.assertNotIn("max_age", self.availability)
        self.assertNotIn(SCHEDULE, self.availability)

    def test_stale_reading_stays_visible_for_every_schedule(self):
        """Superseded: stale battery estimates used to become unavailable."""
        for minutes, max_age in SLEEP_LIMITS:
            extra = {} if minutes is None else {SCHEDULE: SimpleNamespace(state=str(minutes))}
            for age in (
                0, max_age, max_age + 0.001, max_age + 3600, 5.5 * 3600,
                7 * 86400, 365 * 86400,
            ):
                with self.subTest(minutes=minutes, age=age):
                    entities = {
                        VOLTAGE: SimpleNamespace(
                            state="3.85",
                            last_reported=NOW - timedelta(seconds=age),
                            last_changed=NOW - timedelta(days=30),
                        ),
                        **extra,
                    }
                    self.assertEqual(render(self.availability, entities), "True")
                    self.assertEqual(render(self.state, entities), "60")

    def test_outage_reading_shows_last_estimate(self):
        # 2.898 V reported at 12:27:38 UTC, still shown hours later.
        reported = datetime(2026, 12, 5, 12, 27, 38, tzinfo=timezone.utc)
        entities = {VOLTAGE: SimpleNamespace(state="2.898", last_reported=reported)}
        later = datetime(2026, 12, 5, 17, 56, 47, tzinfo=timezone.utc)
        self.assertEqual(render(self.availability, entities, later), "True")
        self.assertEqual(render(self.state, entities, later), "0")

    def test_future_or_invalid_report_time_rejected(self):
        for last_reported in (
            NOW + timedelta(seconds=1), NOW + timedelta(days=1), None, "bad",
        ):
            with self.subTest(last_reported=last_reported):
                entities = {VOLTAGE: SimpleNamespace(state="3.85", last_reported=last_reported)}
                self.assertEqual(render(self.availability, entities), "False")
        self.assertEqual(
            render(self.availability, {VOLTAGE: SimpleNamespace(state="3.85")}), "False"
        )

    def test_stale_invalid_voltage_still_rejected(self):
        for volts in ("1.999", "4.501", "nan", "unknown", "unavailable"):
            with self.subTest(volts=volts):
                entities = {
                    VOLTAGE: SimpleNamespace(
                        state=volts, last_reported=NOW - timedelta(days=1)
                    )
                }
                self.assertEqual(render(self.state, entities), "None")
                self.assertEqual(render(self.availability, entities), "False")


class BatteryReadingTimeTests(unittest.TestCase):
    state = READING_TIME["state"]
    availability = READING_TIME["additional_options"]["availability"]

    def test_metadata(self):
        self.assertEqual(READING_TIME["device_class"], "timestamp")
        self.assertEqual(READING_TIME["device_id"], "c0a5346232e98b8a2866e35e4b81602a")
        self.assertNotIn("unit_of_measurement", READING_TIME)
        self.assertNotIn("availability", READING_TIME)
        self.assertIn(VOLTAGE, self.state)
        self.assertIn("last_reported", self.state)
        self.assertNotIn("now()", self.state)
        self.assertNotIn("this.state", json.dumps(READING_TIME))

    def test_availability_matches_battery_estimate(self):
        self.assertEqual(
            self.availability,
            OPTIONS[BATTERY_ID]["additional_options"]["availability"],
        )

    def test_missing_invalid_or_future_rejected(self):
        self.assertEqual(render(self.availability, {}), "False")
        self.assertEqual(render(self.state, {}), "None")
        for obj in (
            SimpleNamespace(state="3.85"),
            SimpleNamespace(state="3.85", last_reported=None),
            SimpleNamespace(state="3.85", last_reported="bad"),
            SimpleNamespace(state="3.85", last_reported=NOW + timedelta(seconds=1)),
            SimpleNamespace(state="nan", last_reported=NOW),
            SimpleNamespace(state="unavailable", last_reported=NOW),
            SimpleNamespace(state="1.999", last_reported=NOW),
            SimpleNamespace(state="4.501", last_reported=NOW),
        ):
            with self.subTest(obj=obj):
                self.assertEqual(render(self.availability, {VOLTAGE: obj}), "False")
        for obj in (
            SimpleNamespace(state="3.85"),
            SimpleNamespace(state="3.85", last_reported=None),
            SimpleNamespace(state="3.85", last_reported="bad"),
        ):
            with self.subTest(state_obj=obj):
                self.assertEqual(render(self.state, {VOLTAGE: obj}), "None")

    def test_stale_reading_renders_source_time_not_now(self):
        reported = datetime(2026, 12, 5, 12, 27, 38, tzinfo=timezone.utc)
        entities = {VOLTAGE: SimpleNamespace(state="2.898", last_reported=reported)}
        for now in (reported, reported + timedelta(hours=6), reported + timedelta(days=30)):
            with self.subTest(now=now):
                self.assertEqual(render(self.availability, entities, now), "True")
                self.assertEqual(render(self.state, entities, now), "2026-12-05T12:27:38+00:00")

    def test_unchanged_value_advances_with_new_report(self):
        changed = NOW - timedelta(days=2)
        first = NOW - timedelta(minutes=30)
        source = SimpleNamespace(state="3.85", last_reported=first, last_changed=changed)
        entities = {VOLTAGE: source}
        self.assertEqual(render(self.state, entities), first.isoformat())
        self.assertEqual(render(self.availability, entities), "True")
        source.last_reported = NOW
        self.assertEqual(render(self.state, entities), NOW.isoformat())
        self.assertEqual(render(self.availability, entities), "True")
        self.assertEqual(render(OPTIONS[BATTERY_ID]["state"], entities), "60")


if __name__ == "__main__":
    unittest.main()
