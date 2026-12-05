"""Guard the production filter wiring; never resolve or load ESPHome secrets."""

from pathlib import Path
import unittest

import yaml


class ConfigLoader(yaml.SafeLoader):
    pass


for tag in ("!secret", "!lambda"):
    ConfigLoader.add_constructor(tag, lambda loader, node: loader.construct_scalar(node))


class BatteryPipelineTest(unittest.TestCase):
    def test_reporting_gate_follows_continuously_refreshed_full_median(self):
        config = yaml.load(
            Path(__file__).resolve().parents[1]
            .joinpath("snow-depth-sensor-mb7389-production.yaml")
            .read_text(),
            Loader=ConfigLoader,
        )
        battery = next(sensor for sensor in config["sensor"] if sensor.get("id") == "vbat_adc")
        filters = battery["filters"]
        # A gate before the median can freeze a partial batch while maintenance
        # is off, then mix old/new readings on reentry. Native policy tests alone
        # cannot detect that YAML regression.
        self.assertEqual([list(item) for item in filters], [["multiply"], ["median"], ["lambda"]])
        self.assertEqual(filters[0]["multiply"], 2.0)
        self.assertEqual(
            filters[1]["median"],
            {"window_size": 5, "send_every": 5, "send_first_at": 5},
        )
        self.assertIn(
            "snow::policy().accept_battery(millis(), id(ota_mode_switch).state)",
            filters[2]["lambda"],
        )
        self.assertEqual(battery["update_interval"], "250ms")


if __name__ == "__main__":
    unittest.main()
