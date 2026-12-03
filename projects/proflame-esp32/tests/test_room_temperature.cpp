#include "../esphome/room_temperature.h"
#include <cassert>
#include <limits>

int main() {
  using namespace proflame_temperature;
  assert(std::abs(fahrenheit(62.258f, "°F") - 62.258f) < 0.001f);
  assert(std::abs(fahrenheit(20.0f, "°C") - 68.0f) < 0.001f);
  assert(fahrenheit(25.0f, "°C") == 77.0f);
  assert(usable(25, "°C", true, true) == 77.0f);
  for (auto unit : {"", "K", "unknown", "unavailable"})
    assert(std::isnan(fahrenheit(62.0f, unit)));
  for (float value : {NAN, INFINITY, -INFINITY, 20.0f, 120.0f, -40.0f})
    assert(std::isnan(fahrenheit(value, "°F")));
  // No HA subscription, or nothing delivered yet: unavailable.
  assert(std::isnan(usable(62, "°F", false, true)));
  assert(std::isnan(usable(62, "°F", true, false)));
  // HA reports the sensor unavailable/unknown: the homeassistant sensor
  // publishes NAN (HA keeps the unit attribute meanwhile).
  assert(std::isnan(usable(NAN, "°F", true, true)));
  assert(std::isnan(usable(62, "", true, true)));
  // An available reading stays usable however long ago it last changed.
  assert(usable(62, "°F", true, true) == 62);
  // Auto-off after 8 h without a change, across millis() wrap-around.
  assert(!auto_off_due(AUTO_OFF_MS - 1, 0));
  assert(auto_off_due(AUTO_OFF_MS, 0));
  assert(!auto_off_due(10, UINT32_MAX - 10));
  assert(auto_off_due(AUTO_OFF_MS - 11, UINT32_MAX - 10));
}
