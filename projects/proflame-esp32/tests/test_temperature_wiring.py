"""Regression checks for safety-critical ESPHome integration wiring."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
YAML = (ROOT / "esphome/proflame-bench.yaml").read_text()


class TemperatureWiring(unittest.TestCase):
    def test_source_and_units_share_entity(self):
        self.assertEqual(
            YAML.count("entity_id: sensor.basement_basement_presence_sensor_temperature"),
            2,
        )
        self.assertIn("attribute: unit_of_measurement", YAML)

    def test_live_subscription_not_just_logger(self):
        block = YAML.split("  - id: update_room_temp\n")[1].split(
            "  - id: tstat_eval\n"
        )[0]
        self.assertIn("is_connected_with_state_subscription()", block)
        self.assertIn("if (!connected) id(basement_temp_seen) = false;", block)
        self.assertIn("proflame_temperature::usable(", block)
        self.assertNotIn("id(remote_temp_f)", block)
        self.assertNotIn("main_floor_temperature", YAML)

    def test_no_temperature_still_turns_off(self):
        block = YAML.split("  - id: tstat_eval\n")[1].split(
            "  # Start the ESP32 thermostat"
        )[0]
        self.assertIn("if (!have_temp) {\n            want = false;", block)
        self.assertIn("(!want && !have_temp)", block)
        self.assertIn("else id(apply_cmd).execute(-1, 0,", block)

    def test_available_reading_has_no_delivery_timeout(self):
        block = YAML.split("  - id: update_room_temp\n")[1].split(
            "  - id: tstat_eval\n"
        )[0]
        self.assertNotIn("MAX_AGE", YAML)
        self.assertNotIn("basement_temp_ms", YAML)
        self.assertIn("connected, id(basement_temp_seen));", block)

    def test_auto_off_wiring(self):
        evaluate = YAML.split("  - id: tstat_eval\n")[1].split(
            "  # Start the ESP32 thermostat"
        )[0]
        auto_off = evaluate.split("auto_off_due(millis(), id(tstat_activity_ms))")[1]
        auto_off = auto_off.split("return;")[0]
        self.assertIn("id(tstat_mode) = 0;", auto_off)
        self.assertIn("id(request_off).execute();", auto_off)
        # Checked right after the inactive early return, before anything that
        # could return while the thermostat keeps running.
        self.assertLess(
            evaluate.index("auto_off_due("), evaluate.index("apply_cmd).is_running()")
        )
        start = YAML.split("  - id: start_tstat\n")[1].split("  - id: request_off")[0]
        self.assertIn("id(tstat_activity_ms) = millis();", start)
        target = YAML.split("    set_target_temperature_action:\n")[1].split("select:")[0]
        self.assertIn("id(tstat_activity_ms) = millis();", target)
        flame = YAML.split("    id: flame_height\n")[1].split("  - platform: template")[0]
        self.assertIn("id(tstat_activity_ms) = millis();", flame)

    def test_only_start_turns_thermostat_on(self):
        # Every path that turns the thermostat on must also restart the
        # auto-off timer, so only start_tstat may set a nonzero mode.
        start = YAML.split("  - id: start_tstat\n")[1].split("  - id: request_off")[0]
        rest = YAML.replace(start, "")
        for line in rest.splitlines():
            if "id(tstat_mode) = " in line:
                self.assertIn("id(tstat_mode) = 0;", line)
        self.assertIn("id(tstat_mode) = m;", start)

    def test_home_assistant_disconnect_forgets_reading(self):
        block = YAML.split("  on_client_disconnected:\n")[1].split("  encryption:")[0]
        self.assertIn('client_info.rfind("Home Assistant", 0) == 0', block)
        self.assertIn("id(basement_temp_seen) = false;", block)

    def test_reboot_does_not_restore_thermostat(self):
        self.assertIn(
            "{id: tstat_mode, type: int, restore_value: false, initial_value: '0'}",
            YAML,
        )


if __name__ == "__main__":
    unittest.main()
