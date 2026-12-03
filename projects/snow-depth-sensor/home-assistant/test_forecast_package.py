"""Render the actual package Jinja; no second implementation of its policy."""

import ast
import copy
from datetime import datetime, timedelta, timezone
import math
from pathlib import Path
from types import SimpleNamespace
import unittest

from jinja2 import StrictUndefined
from jinja2.sandbox import SandboxedEnvironment
import yaml


PACKAGE = yaml.safe_load(Path(__file__).with_name("package.yaml").read_text())
BLOCK = PACKAGE["template"][0]
POLICY = BLOCK["actions"][-1]["variables"]["forecast_policy"]
ENTITIES = ("weather.forecast_home", "weather.home")
NOW = datetime(2026, 12, 3, 12, 15, tzinfo=timezone.utc)


def as_datetime(value, default=None):
    try:
        if isinstance(value, datetime):
            return value
        if not isinstance(value, str):
            return default
        return datetime.fromisoformat(value.replace("Z", "+00:00"))
    except (ValueError, TypeError):
        return default


def as_timestamp(value, default=None):
    try:
        if isinstance(value, (float, int)):
            return value if math.isfinite(value) else default
        result = as_datetime(value)
        return result.timestamp() if result is not None else default
    except (ValueError, TypeError, OverflowError):
        return default


def is_number(value):
    try:
        return math.isfinite(float(value))
    except (TypeError, ValueError, OverflowError):
        return False


class States(dict):
    def __call__(self, entity):
        return self[entity].state if entity in self else "unknown"


class ForecastPackageTests(unittest.TestCase):
    def setUp(self):
        self.states = States({
            entity: SimpleNamespace(state="partlycloudy", last_reported=NOW)
            for entity in ENTITIES
        })
        self.units = {entity: "°F" for entity in ENTITIES}
        self.rows = [
            {
                "datetime": (NOW + timedelta(hours=hour)).isoformat(),
                "condition": "partlycloudy",
                "temperature": 40,
                "precipitation": 0,
            }
            for hour in range(1, 13)
        ]
        self.responses = {
            variable: {entity: {"forecast": copy.deepcopy(self.rows)}}
            for variable, entity in zip(
                ("met_forecast", "open_meteo_forecast"), ENTITIES
            )
        }
        self.env = SandboxedEnvironment(undefined=StrictUndefined)
        self.env.globals.update(
            now=lambda: NOW,
            as_datetime=as_datetime,
            as_timestamp=as_timestamp,
            is_number=is_number,
            states=self.states,
            state_attr=lambda entity, attr: self.units[entity]
            if attr == "temperature_unit" else None,
        )

    def rows_for(self, index=0):
        return self.responses[
            ("met_forecast", "open_meteo_forecast")[index]
        ][ENTITIES[index]]["forecast"]

    def render(self):
        return ast.literal_eval(
            self.env.from_string(POLICY).render(**self.responses).strip()
        )

    def assert_minutes(self, minutes):
        result = self.render()
        self.assertEqual(result["minutes"], minutes)
        self.assertEqual(result["valid_until"], NOW.timestamp() + 35 * 60)
        self.assertEqual(result["fetched_at"], NOW.timestamp())
        # Also render the actual sensor templates, including the firmware contract.
        sensor = BLOCK["sensor"][0]
        self.assertEqual(
            int(self.env.from_string(sensor["state"]).render(forecast_policy=result)),
            minutes,
        )
        for key in ("valid_until", "fetched_at"):
            self.assertEqual(
                float(self.env.from_string(sensor["attributes"][key]).render(
                    forecast_policy=result
                )),
                result[key],
            )
        return result

    def test_clear_both(self):
        result = self.assert_minutes(360)
        self.assertEqual(result["reason"], "both_forecasts_clear")
        self.assertTrue(all(s["usable"] for s in result["sources"].values()))

    def test_weather_risk_either_provider(self):
        for index in range(2):
            for condition in ("snowy", "snowy-rainy"):
                with self.subTest(index=index, condition=condition):
                    self.setUp()
                    self.rows_for(index)[-1]["condition"] = condition
                    self.assert_minutes(60)

    def test_current_snow_overrides_everything(self):
        for condition in ("snowy", "snowy-rainy"):
            self.states[ENTITIES[1]].state = condition
            self.responses = {"met_forecast": {}, "open_meteo_forecast": {}}
            self.assert_minutes(30)

    def test_stale_or_future_current_snow_does_not_renew_fast_mode(self):
        for age in (10801, -1):
            for condition in ("snowy", "snowy-rainy"):
                self.setUp()
                self.states[ENTITIES[1]].state = condition
                self.states[ENTITIES[1]].last_reported = NOW - timedelta(seconds=age)
                self.assert_minutes(180)

    def test_precipitation_temperature_boundaries(self):
        for unit, temperature, precipitation, expected in [
            ("°F", 38, 0.01, 60), ("°F", 38.001, 0.01, 360),
            ("°F", 10, 0, 360), ("°C", 3.333333333, 0.1, 60),
            ("°C", 3.34, 0.1, 360), ("°C", -10, 0.1, 60),
            ("F", "38", "0.01", 60), ("C", 0, 1, 60),
        ]:
            with self.subTest(unit=unit, temperature=temperature):
                self.setUp()
                self.units[ENTITIES[0]] = unit
                self.rows_for()[0].update(
                    temperature=temperature, precipitation=precipitation
                )
                self.assert_minutes(expected)

    def test_failures_empty_and_malformed_responses(self):
        for response in ({}, None, [], "bad", {ENTITIES[0]: None},
                         {ENTITIES[0]: {"forecast": []}},
                         {ENTITIES[0]: {"forecast": "bad"}},
                         {ENTITIES[0]: {"forecast": {}}}):
            with self.subTest(response=response):
                self.setUp()
                self.responses["met_forecast"] = response
                self.assert_minutes(180)
                self.rows_for(1)[0]["condition"] = "snowy"
                self.assert_minutes(60)

    def test_malformed_slots(self):
        for field, value in [
            ("datetime", "broken"), ("datetime", None),
            ("datetime", "2026-12-03T13:15:00"),  # timezone required
            ("datetime", float("inf")), ("datetime", []), ("datetime", {}),
            ("datetime", NOW.timestamp() + 3600), ("temperature", None),
            ("temperature", float("nan")), ("temperature", "inf"),
            ("temperature", True), ("precipitation", None),
            ("precipitation", -1), ("precipitation", float("inf")),
            ("precipitation", False), ("condition", None),
            ("condition", "unknown"),
        ]:
            with self.subTest(field=field, value=value):
                self.setUp()
                self.rows_for()[0][field] = value
                self.assert_minutes(180)
        self.setUp()
        self.rows_for()[0] = None
        self.assert_minutes(180)

    def test_missing_field_and_unknown_unit(self):
        for field in ("temperature", "precipitation", "datetime", "condition"):
            self.setUp()
            del self.rows_for()[0][field]
            self.assert_minutes(180)
        self.setUp()
        self.units[ENTITIES[0]] = "K"
        self.assert_minutes(180)

    def test_malformed_snow_is_still_risk(self):
        self.rows_for()[0].update(condition="snowy", temperature=None)
        self.assert_minutes(60)

    def test_stale_unavailable_and_missing_current_weather(self):
        for age, expected in ((10800, 360), (10801, 180), (-1, 180)):
            self.states[ENTITIES[0]].last_reported = NOW - timedelta(seconds=age)
            self.assert_minutes(expected)
        for state in ("unknown", "unavailable"):
            self.setUp()
            self.states[ENTITIES[0]].state = state
            self.assert_minutes(180)
        self.setUp()
        del self.states[ENTITIES[0]]
        self.assert_minutes(180)

    def test_stale_source_risk_remains_conservative(self):
        self.states[ENTITIES[0]].last_reported = NOW - timedelta(hours=4)
        self.rows_for()[0]["condition"] = "snowy"
        self.assert_minutes(60)

    def test_sparse_duplicate_and_missing_end_coverage(self):
        for indices in ([0, 11], list(range(10)), list(range(2, 12)),
                        [0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11]):
            self.setUp()
            rows = self.rows_for()
            rows[:] = [rows[i] for i in indices]
            self.assert_minutes(180)
        self.setUp()
        self.rows_for().append(copy.deepcopy(self.rows_for()[0]))
        self.assert_minutes(180)

    def test_coverage_boundary_and_unsorted_rows(self):
        self.rows_for().reverse()
        self.assert_minutes(360)
        self.setUp()
        self.rows_for().pop(0)  # First at 2h, last at 12h, 11 hourly entries.
        self.rows_for().reverse()
        self.assert_minutes(180)
        self.setUp()
        self.rows_for().pop()  # First at 1h, last at 11h, 11 hourly entries.
        self.assert_minutes(180)

    def test_past_now_and_after_horizon_do_not_trigger_risk(self):
        for hours in (-1, 0, 12.001, 24):
            self.setUp()
            row = copy.deepcopy(self.rows[0])
            row.update(datetime=(NOW + timedelta(hours=hours)).isoformat(),
                       condition="snowy")
            self.rows_for().append(row)
            self.assert_minutes(360)

    def test_forecast_starts_tomorrow_is_not_clear(self):
        for row in self.rows_for():
            row["datetime"] = (
                as_datetime(row["datetime"]) + timedelta(days=1)
            ).isoformat()
        self.assert_minutes(180)

    def test_timezone_offsets_and_z(self):
        for row in self.rows_for():
            row["datetime"] = as_datetime(row["datetime"]).astimezone(
                timezone(timedelta(hours=-6))
            ).isoformat()
        for row in self.rows_for(1):
            row["datetime"] = row["datetime"].replace("+00:00", "Z")
        self.assert_minutes(360)

    def test_structure_and_independent_response_reset(self):
        self.assertEqual(BLOCK["triggers"], [
            {"trigger": "time_pattern", "minutes": "/15"},
            {"trigger": "homeassistant", "event": "start"},
            {"trigger": "event", "event_type": "snow_sensor_refresh_forecast"},
        ])
        self.assertEqual(BLOCK["actions"][0]["variables"],
                         {"met_forecast": {}, "open_meteo_forecast": {}})
        for action, entity in zip(BLOCK["actions"][1:3], ENTITIES):
            self.assertEqual(action["action"], "weather.get_forecasts")
            self.assertEqual(action["data"], {"type": "hourly"})
            self.assertEqual(action["target"], {"entity_id": entity})
            self.assertIs(action["continue_on_error"], True)
        sensor = BLOCK["sensor"][0]
        self.assertEqual(sensor["name"],
                         "Front Yard Snow Depth Sensor Forecast Sleep Minutes")
        self.assertEqual(sensor["unique_id"], "snow_sensor_forecast_sleep_minutes")
        self.assertEqual(sensor["unit_of_measurement"], "min")


if __name__ == "__main__":
    unittest.main()
