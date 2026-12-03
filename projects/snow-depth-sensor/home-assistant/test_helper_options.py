"""Render the shipped JSON templates against small, strict HA-global mocks."""

import json
import math
from datetime import datetime, timedelta, timezone
from pathlib import Path
from types import SimpleNamespace
import unittest

from jinja2 import Environment, StrictUndefined


OPTIONS = json.loads(Path(__file__).with_name("helper-options.json").read_text())
NOW = datetime(2026, 12, 3, 12, tzinfo=timezone.utc)
DISTANCE = "sensor.snow_depth_sensor_a02yyuw_distance"
SNOW_DEPTH = "sensor.front_yard_snow_depth_sensor_snow_sensor_calibrated_snow_depth"
CASES = (
    ("01KC06WNTDJPEMJH7KHSZT12RT", SNOW_DEPTH, "in", "distance"),
    ("01KXEXAYHBG7SQYJ99GPGYM1XD", DISTANCE, "in", "distance"),
    (
        "01KXEXC28KPJQ6J4BV6MAV7190",
        "sensor.front_yard_snow_depth_sensor_snow_sensor_battery_voltage",
        "V",
        "voltage",
    ),
    (
        "01KXEXC2R9D8Q8JBMM3Z7S335S",
        "sensor.front_yard_snow_depth_sensor_snow_sensor_battery",
        "%",
        "battery",
    ),
)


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
        for entry_id, source, *_ in CASES:
            template = OPTIONS[entry_id]["additional_options"]["availability"]
            # last_changed is deliberately ancient; unchanged fresh reports count.
            for age, available in (
                (0, True), (900, True), (1499.999, True), (1500, True),
                (1500.001, False), (3600, False), (-1, False),
            ):
                with self.subTest(entry_id=entry_id, age=age):
                    entities = {
                        source: SimpleNamespace(
                            state="34.6",
                            last_reported=NOW - timedelta(seconds=age),
                            last_changed=NOW - timedelta(days=7),
                        )
                    }
                    self.assertEqual(render(template, entities), str(available))

    def test_clock_expiration_without_source_change(self):
        for entry_id, source, *_ in CASES:
            entities = {source: SimpleNamespace(state="34.6", last_reported=NOW)}
            template = OPTIONS[entry_id]["additional_options"]["availability"]
            self.assertEqual(render(template, entities), "True")
            self.assertEqual(
                render(template, entities, NOW + timedelta(seconds=1501)), "False"
            )

    def test_adaptive_sleep_freshness(self):
        schedule_id = "sensor.front_yard_snow_depth_sensor_snow_sensor_next_sleep_minutes"
        for entry_id, source, *_ in CASES:
            template = OPTIONS[entry_id]["additional_options"]["availability"]
            for minutes in (30, 60, 180, 360):
                entities = {
                    source: SimpleNamespace(state="34.6", last_reported=NOW),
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
                    source: SimpleNamespace(state="34.6", last_reported=NOW),
                    schedule_id: SimpleNamespace(state=invalid),
                }
                self.assertEqual(
                    render(template, entities, NOW + timedelta(seconds=1501)), "False"
                )

    def test_missing_or_invalid_report_timestamp(self):
        for entry_id, source, *_ in CASES:
            template = OPTIONS[entry_id]["additional_options"]["availability"]
            for obj in (
                SimpleNamespace(state="34.6"),
                SimpleNamespace(state="34.6", last_reported=None),
                SimpleNamespace(state="34.6", last_reported="bad"),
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
        for entry_id, source, *_ in CASES[1:]:
            for value in ("0", "37.0079", "4.125", "99.3", "-1", "1e2"):
                with self.subTest(entry_id=entry_id, value=value):
                    entities = {source: SimpleNamespace(state=value, last_reported=NOW)}
                    self.assertEqual(float(render(OPTIONS[entry_id]["state"], entities)), float(value))
                    self.assertEqual(
                        render(OPTIONS[entry_id]["additional_options"]["availability"], entities),
                        "True",
                    )


if __name__ == "__main__":
    unittest.main()
