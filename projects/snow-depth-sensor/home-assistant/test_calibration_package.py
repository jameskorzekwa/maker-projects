"""Render the exact shipped calibration Jinja with strict HA-global mocks."""

import json
from pathlib import Path
import unittest

from jinja2 import Environment, StrictUndefined
import yaml

from test_helper_options import NOW, as_timestamp, is_number


PACKAGE = yaml.safe_load(Path(__file__).with_name("calibration.yaml").read_text())
SCRIPTS = PACKAGE["script"]
WRITER = SCRIPTS["snow_sensor_enqueue_calibration"]["sequence"]
PAYLOAD = next(step["variables"]["payload"] for step in WRITER if "variables" in step)
STATUS = PACKAGE["template"][0]["sensor"][0]
REQUEST = "input_text.snow_sensor_calibration_request"
RESULT = "sensor.front_yard_snow_depth_sensor_snow_sensor_calibration_result"
BASELINE = "sensor.front_yard_snow_depth_sensor_snow_sensor_ground_baseline"
KNOWN = "input_number.snow_sensor_known_depth_inches"


def from_json(value, default):
    try:
        return json.loads(value)
    except (ValueError, TypeError):
        return default


def render(template, entities=None, **variables):
    env = Environment(undefined=StrictUndefined)
    env.filters.update(from_json=from_json, to_json=json.dumps)
    env.globals.update(
        states=lambda entity: (entities or {}).get(entity, "unknown"),
        now=lambda: NOW,
        as_timestamp=as_timestamp,
        is_number=is_number,
    )
    return env.from_string(template).render(**variables).strip()


class CalibrationTests(unittest.TestCase):
    def payload(self, depth=6.5, lifetime=3600, previous="unknown"):
        return json.loads(render(PAYLOAD, {REQUEST: previous}, depth=depth, lifetime=lifetime))

    def test_persistent_helpers_and_serialized_writer(self):
        number = PACKAGE["input_number"]["snow_sensor_known_depth_inches"]
        self.assertEqual((number["min"], number["max"], number["step"]), (0, 120, 0.1))
        self.assertEqual(number["unit_of_measurement"], "in")
        self.assertNotIn("initial", number)
        text = PACKAGE["input_text"]["snow_sensor_calibration_request"]
        self.assertNotIn("initial", text)
        self.assertEqual(text["max"], 255)
        self.assertTrue(all(script["mode"] == "queued" for script in SCRIPTS.values()))
        writes = [step for step in WRITER if step.get("action") == "input_text.set_value"]
        self.assertEqual(len(writes), 1)
        self.assertEqual(writes[0]["target"]["entity_id"], REQUEST)
        self.assertEqual(writes[0]["data"]["value"], "{{ payload }}")

    def test_known_depth_snapshot_and_one_hour(self):
        script = SCRIPTS["snow_sensor_calibrate_known_depth"]["sequence"]
        snapshot = render(script[0]["variables"]["depth_snapshot"], {KNOWN: "6.5"})
        depth = render(script[1]["data"]["depth"], {KNOWN: "8.0"}, depth_snapshot=snapshot)
        lifetime = script[1]["data"]["lifetime"]
        self.assertEqual(float(depth), 6.5)
        self.assertEqual(lifetime, 3600)
        payload = self.payload(float(depth), lifetime)
        self.assertEqual(payload["depth"], 6.5)
        self.assertEqual(payload["expires"] - payload["issued"], 3600)
        self.assertEqual(payload["v"], 1)
        self.assertIsInstance(payload["id"], str)
        self.assertEqual(int(payload["id"]), int(NOW.timestamp() * 1000))
        self.assertLessEqual(len(json.dumps(payload)), 255)

    def test_bare_ground_zero_eight_hours(self):
        data = SCRIPTS["snow_sensor_calibrate_bare_ground"]["sequence"][0]["data"]
        self.assertEqual(data, {"depth": 0, "lifetime": 28800})
        payload = self.payload(**data)
        self.assertEqual(payload["depth"], 0)
        self.assertEqual(payload["expires"] - payload["issued"], 8 * 3600)

    def test_monotonic_id_same_millisecond_and_clock_rollback(self):
        previous = self.payload()
        for offset in (0, 100000):
            previous["id"] = str(int(NOW.timestamp() * 1000) + offset)
            next_payload = self.payload(previous=json.dumps(previous))
            self.assertEqual(int(next_payload["id"]), int(previous["id"]) + 1)
        for invalid in ("unknown", "unavailable", "", "[]", "null", '"bad"', "{"):
            self.assertEqual(self.payload(previous=invalid)["id"], self.payload()["id"])

    def test_invalid_known_depth_and_lifetime(self):
        invalid_depth = WRITER[0]["if"][0]["value_template"]
        for value in ("unknown", "unavailable", "", "bad", "nan", "inf", "-inf", -0.1, 120.1, None):
            self.assertEqual(render(invalid_depth, depth=value), "True")
        self.assertEqual(render(invalid_depth), "True")
        for value in (0, 6.5, 120):
            self.assertEqual(render(invalid_depth, depth=value), "False")
        invalid_lifetime = WRITER[1]["if"][0]["value_template"]
        for depth, lifetime in ((6.5, 28800), (0, 0), (0, "3600"), (0, 3601)):
            self.assertEqual(render(invalid_lifetime, depth=depth, lifetime=lifetime), "True")

    def test_matching_result_only(self):
        request = self.payload()
        entities = {REQUEST: json.dumps(request)}
        for status in ("applied", "failed", "rejected", "expired"):
            entities[RESULT] = json.dumps({"id": request["id"], "status": status})
            self.assertEqual(render(STATUS["state"], entities), status)
            entities[RESULT] = json.dumps({"id": "old", "status": status})
            self.assertEqual(render(STATUS["state"], entities), "pending")
        entities[RESULT] = json.dumps({"id": int(request["id"]), "status": "applied"})
        self.assertEqual(render(STATUS["state"], entities), "pending")

    def test_unknown_results_and_baseline(self):
        for invalid in ("unknown", "unavailable", "", "bad", "null", "[]", "3"):
            entities = {REQUEST: json.dumps(self.payload()), RESULT: invalid, BASELINE: invalid}
            self.assertEqual(render(STATUS["state"], entities), "pending")
            self.assertEqual(
                render(STATUS["attributes"]["ground_baseline_inches"], entities),
                "3.0" if invalid == "3" else "None",
            )
        self.assertEqual(render(STATUS["attributes"]["ground_baseline_inches"], {BASELINE: "43.5"}), "43.5")
        self.assertEqual(render(STATUS["state"]), "idle")

    def test_expiry_boundaries_both_ttls_and_matching_applied_persists(self):
        for lifetime in (3600, 28800):
            for remaining, expected in ((1, "pending"), (0, "expired"), (-1, "expired")):
                request = self.payload(depth=0, lifetime=lifetime)
                request["issued"] = int(NOW.timestamp()) - lifetime + remaining
                request["expires"] = request["issued"] + lifetime
                entities = {REQUEST: json.dumps(request)}
                self.assertEqual(render(STATUS["state"], entities), expected)
                entities[RESULT] = json.dumps({"id": request["id"], "status": "applied"})
                self.assertEqual(render(STATUS["state"], entities), "applied")


if __name__ == "__main__":
    unittest.main()
